//===-- IA64FrameLowering.cpp - IA64 Frame Information --------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file contains the IA64 implementation of TargetFrameLowering.
//
//===----------------------------------------------------------------------===//

#include "IA64FrameLowering.h"
#include "IA64MachineFunctionInfo.h"
#include "IA64RegisterInfo.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/TargetInstrInfo.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"

using namespace llvm;

// hasFP - Return true if the specified function should have a dedicated frame
// pointer register.
bool IA64FrameLowering::hasFPImpl(const MachineFunction &MF) const {
  return MF.getFrameInfo().hasVarSizedObjects();
}

/// The regmask of a returns_twice call (setjmp, vfork) clobbers r32-r127
/// (see IA64TargetLowering::AdjustInstrPostInstrSelection). The registers
/// that hold the caller's ar.pfs and rp are written once in the prologue and
/// only read in the epilogue, and longjmp gives back the frame as it was
/// flushed, so these two registers keep their values. Mark them preserved in
/// each such regmask, so that the epilogue does not read a register that the
/// machine verifier sees as clobbered.
static void preserveFrameSavesAcrossReturnsTwice(MachineFunction &MF,
                                                 Register PFSReg,
                                                 Register RPReg) {
  if (!MF.exposesReturnsTwice())
    return;
  for (MachineBasicBlock &MBB : MF)
    for (MachineInstr &MI : MBB) {
      if (!MI.isCall())
        continue;
      for (MachineOperand &MO : MI.operands()) {
        if (!MO.isRegMask())
          continue;
        // The mask belongs to this call alone (MF.allocateRegMask).
        uint32_t *Mask = const_cast<uint32_t *>(MO.getRegMask());
        for (Register R : {PFSReg, RPReg})
          if (R)
            Mask[R.id() / 32] |= 1u << (R.id() % 32);
      }
    }
}

void IA64FrameLowering::emitPrologue(MachineFunction &MF,
                                     MachineBasicBlock &MBB) const {
  MachineBasicBlock::iterator MBBI = MBB.begin();
  MachineFrameInfo &MFI = MF.getFrameInfo();
  const TargetInstrInfo *TII = MF.getSubtarget().getInstrInfo();
  bool FP = hasFP(MF);
  DebugLoc DL;

  // First, handle the 'alloc' instruction, which must be at the top of any
  // function. There are 96 stacked GPRs the RSE worries about.
  unsigned NumStackedGPRsUsed = 0;
  for (unsigned i = 0; i != IA64NumStackedGPRs; ++i) {
    // SkipRegMaskTest: count a stacked register only if it is really allocated
    // to a value here, not merely clobbered by a call's regmask. A
    // returns_twice (vfork/setjmp) call carries a regmask clobbering all of
    // r32-r127 (see IA64TargetLowering::AdjustInstrPostInstrSelection) to keep
    // values out of the RSE-backed frame across it; without skipping the mask
    // that would size this 'alloc' to the full 96-register frame.
    if (MF.getRegInfo().isPhysRegUsed(getIA64StackedGPR(i),
                                      /*SkipRegMaskTest=*/true))
      NumStackedGPRsUsed = i + 1; // i+1, not ++ - consider fn(fp, fp, int)
  }

  // The rotating area (r32 and up) is part of the locals.
  unsigned NumRotatingGRs = MF.getInfo<IA64FunctionInfo>()->getRotatingGRs();
  NumStackedGPRsUsed = std::max(NumStackedGPRsUsed, NumRotatingGRs);

  unsigned NumOutRegsUsed = MF.getInfo<IA64FunctionInfo>()->OutRegsUsed;

  IA64FunctionInfo *FInfo = MF.getInfo<IA64FunctionInfo>();

  // Park the caller's ar.pfs in a fixed stacked local for the whole function.
  // This simplifies the annotations for gas to generate unwind information
  // (emitted later in IA64AsmPrinter): a single '.save ar.pfs, <reg>' directive
  // is valid for the entire body.
  Register SavedPFSReg = getIA64StackedGPR(NumStackedGPRsUsed);
  ++NumStackedGPRsUsed;
  FInfo->setSavedPFSReg(SavedPFSReg);

  // For a non-leaf function, br.call overwrites the return pointer (b0/rp), so
  // we must preserve the caller's return address for our own br.ret.
  // A static register is picked deliberately for the entire function body to
  // simplify unwinding (see above).
  Register SavedRPReg;
  if (MFI.hasCalls()) {
    SavedRPReg = getIA64StackedGPR(NumStackedGPRsUsed);
    ++NumStackedGPRsUsed;
    FInfo->setSavedRPReg(SavedRPReg);
  }
  preserveFrameSavesAcrossReturnsTwice(MF, SavedPFSReg, SavedRPReg);

  // A frame of variable size (alloca) keeps the previous stack pointer (psp)
  // in a stacked local for the whole function: the unwinder cannot get psp
  // from sp, which the allocas move (.vframe, emitted in IA64AsmPrinter).
  Register PSPReg;
  if (FP) {
    PSPReg = getIA64StackedGPR(NumStackedGPRsUsed);
    ++NumStackedGPRsUsed;
  }

  // The whole stacked frame - locals (the allocator's plus our ar.pfs/rp saves)
  // and the outputs (out0-out7, placed by gas above the locals) - must fit in
  // the 96-register window. getReservedRegs guarantees this by capping the
  // allocator's locals: it reserves the top 10 stacked GPRs (8 outputs + the rp
  // save + the ar.pfs save).
  assert(NumStackedGPRsUsed + NumOutRegsUsed <= IA64NumStackedGPRs &&
         "stacked-GPR frame overflow: locals + saves + outputs > 96");

  // 'alloc' must be the first instruction in the function; its destination is
  // the parked ar.pfs local. Mark that operand as a Define: 'alloc' writes the
  // caller's ar.pfs into it, and the bundling pass needs to see that write so
  // it inserts the mandatory stop before any instruction that reads the
  // register - notably the epilogue's 'mov ar.pfs = <reg>'. (Using 'alloc's
  // result, or any register it renames, in the same instruction group is
  // illegal and faults with SIGILL.) Tag it (and the rest of the prologue
  // below) as frame setup so the asm printer can hang the IA-64 unwind
  // directives (.prologue / .save ar.pfs / .save rp / .fframe) off the right
  // instructions.
  BuildMI(MBB, MBBI, DL, TII->get(IA64::ALLOC))
      .addReg(SavedPFSReg, RegState::Define)
      .addImm(0)
      .addImm(NumStackedGPRsUsed)
      .addImm(NumOutRegsUsed)
      .addImm(NumRotatingGRs)
      .setMIFlag(MachineInstr::FrameSetup);

  // The ar.pfs local is defined by 'alloc' here and used by emitEpilogue's
  // restore in another block; mark it live across the whole function so its
  // value is correctly seen as live everywhere.
  for (MachineBasicBlock &Block : MF)
    if (&Block != &MBB)
      Block.addLiveIn(SavedPFSReg);

  // Save the incoming return pointer into its parked local, and likewise mark
  // it live across the function.
  if (SavedRPReg) {
    BuildMI(MBB, MBBI, DL, TII->get(IA64::MOV), SavedRPReg)
        .addReg(IA64::rp)
        .setMIFlag(MachineInstr::FrameSetup);
    for (MachineBasicBlock &Block : MF)
      if (&Block != &MBB)
        Block.addLiveIn(SavedRPReg);
  }

  // Get the number of bytes to allocate from the FrameInfo.
  unsigned NumBytes = MFI.getStackSize();

  if (FP) {
    NumBytes += 8; // reserve space for the old FP
    BuildMI(MBB, MBBI, DL, TII->get(IA64::MOV), PSPReg)
        .addReg(IA64::r12)
        .setMIFlag(MachineInstr::FrameSetup);
  }

  // Do we need to allocate space on the stack?
  if (NumBytes == 0)
    return;

  // Add 16 bytes at the bottom of the stack (scratch area) and round the size
  // to a multiple of the alignment.
  unsigned Align = getStackAlign().value();
  unsigned Size = 16;
  NumBytes = (NumBytes + Size + Align - 1) / Align * Align;
  MFI.setStackSize(NumBytes);

  // Adjust the stack pointer: r12 -= NumBytes.
  if (NumBytes <= 8191) {
    BuildMI(MBB, MBBI, DL, TII->get(IA64::ADDIMM22), IA64::r12)
        .addReg(IA64::r12)
        .addImm(-(int64_t)NumBytes)
        .setMIFlag(MachineInstr::FrameSetup);
  } else { // use r22 as a scratch register
    BuildMI(MBB, MBBI, DL, TII->get(IA64::MOVLIMM64), IA64::r22)
        .addImm(-(int64_t)NumBytes)
        .setMIFlag(MachineInstr::FrameSetup);
    BuildMI(MBB, MBBI, DL, TII->get(IA64::ADD), IA64::r12)
        .addReg(IA64::r12)
        .addReg(IA64::r22)
        .setMIFlag(MachineInstr::FrameSetup);
  }

  // Now, if we need to, save the old FP and set the new one. The save slot
  // sits at [r12+16, r12+24), above the 16-byte scratch area at [r12, r12+16)
  // that the psABI lets any callee clobber; storing at offset 0 would let a
  // call destroy the saved FP before the epilogue restores it.
  if (FP) {
    BuildMI(MBB, MBBI, DL, TII->get(IA64::ADDIMM22), IA64::r22)
        .addReg(IA64::r12)
        .addImm(16)
        .setMIFlag(MachineInstr::FrameSetup);
    BuildMI(MBB, MBBI, DL, TII->get(IA64::ST8))
        .addReg(IA64::r22)
        .addReg(IA64::r5)
        .setMIFlag(MachineInstr::FrameSetup);
    BuildMI(MBB, MBBI, DL, TII->get(IA64::MOV), IA64::r5)
        .addReg(IA64::r12)
        .setMIFlag(MachineInstr::FrameSetup);
  }
}

void IA64FrameLowering::emitEpilogue(MachineFunction &MF,
                                     MachineBasicBlock &MBB) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  const TargetInstrInfo *TII = MF.getSubtarget().getInstrInfo();
  MachineBasicBlock::iterator MBBI = std::prev(MBB.end());
  assert(MBBI->getOpcode() == IA64::RET &&
         "Can only insert epilog into returning blocks");
  DebugLoc DL = MBBI->getDebugLoc();
  bool FP = hasFP(MF);

  unsigned NumBytes = MFI.getStackSize();

  // Restore the caller's ar.pfs from the local 'alloc' parked it in, so our
  // br.ret lets the register stack engine recover the caller's frame. Every
  // function has this save (see emitPrologue), so the register is always valid.
  // Keeping it live here anchors the '.save ar.pfs' unwind region across the
  // whole body.
  // A rotating general register can hold NaT from a speculative load of a
  // while loop. After br.ret it is an output register of the caller: clear
  // it (see IA64FunctionInfo::RotatingGRsMayBeNaT).
  const IA64FunctionInfo *FI = MF.getInfo<IA64FunctionInfo>();
  if (FI->rotatingGRsMayBeNaT())
    for (unsigned I = 0, E = FI->getRotatingGRs(); I != E; ++I)
      BuildMI(MBB, MBBI, DL, TII->get(IA64::ADDS), getIA64StackedGPR(I))
          .addReg(IA64::r0)
          .addImm(0)
          .setMIFlag(MachineInstr::FrameDestroy);

  Register SavedPFSReg = MF.getInfo<IA64FunctionInfo>()->getSavedPFSReg();
  BuildMI(MBB, MBBI, DL, TII->get(IA64::MOV_TO_AR_PFS), IA64::AR_PFS)
      .addReg(SavedPFSReg)
      .setMIFlag(MachineInstr::FrameDestroy);

  // Restore the incoming return pointer (b0/rp) from the local the prologue
  // parked it in, so our br.ret returns to the caller. This also keeps that
  // local live, anchoring the '.save rp' unwind region across the whole body.
  if (Register SavedRPReg = MF.getInfo<IA64FunctionInfo>()->getSavedRPReg())
    BuildMI(MBB, MBBI, DL, TII->get(IA64::MOV), IA64::rp)
        .addReg(SavedRPReg)
        .setMIFlag(MachineInstr::FrameDestroy);

  // If we need to, restore the old FP.
  if (FP) {
    // Compute the address of the save slot (see emitPrologue) before r5 is
    // overwritten below.
    BuildMI(MBB, MBBI, DL, TII->get(IA64::ADDIMM22), IA64::r22)
        .addReg(IA64::r5)
        .addImm(16)
        .setMIFlag(MachineInstr::FrameDestroy);
    // Copy the FP into the SP (discards allocas).
    BuildMI(MBB, MBBI, DL, TII->get(IA64::MOV), IA64::r12)
        .addReg(IA64::r5)
        .setMIFlag(MachineInstr::FrameDestroy);
    // Restore the FP.
    BuildMI(MBB, MBBI, DL, TII->get(IA64::LD8), IA64::r5)
        .addReg(IA64::r22)
        .setMIFlag(MachineInstr::FrameDestroy);
  }

  if (NumBytes != 0) {
    if (NumBytes <= 8191) {
      BuildMI(MBB, MBBI, DL, TII->get(IA64::ADDIMM22), IA64::r12)
          .addReg(IA64::r12)
          .addImm(NumBytes)
          .setMIFlag(MachineInstr::FrameDestroy);
    } else {
      BuildMI(MBB, MBBI, DL, TII->get(IA64::MOVLIMM64), IA64::r22)
          .addImm(NumBytes)
          .setMIFlag(MachineInstr::FrameDestroy);
      BuildMI(MBB, MBBI, DL, TII->get(IA64::ADD), IA64::r12)
          .addReg(IA64::r12)
          .addReg(IA64::r22)
          .setMIFlag(MachineInstr::FrameDestroy);
    }
  }
}

MachineBasicBlock::iterator IA64FrameLowering::eliminateCallFramePseudoInstr(
    MachineFunction &MF, MachineBasicBlock &MBB,
    MachineBasicBlock::iterator I) const {
  const TargetInstrInfo *TII = MF.getSubtarget().getInstrInfo();

  if (hasFP(MF)) {
    // If we have a frame pointer, turn the adjcallstackup instruction into a
    // 'sub sp, <amt>' and the adjcallstackdown instruction into 'add sp,
    // <amt>'.
    MachineInstr &Old = *I;
    unsigned Amount = Old.getOperand(0).getImm();
    DebugLoc DL = Old.getDebugLoc();
    if (Amount != 0) {
      // Keep the stack aligned: round up to the next alignment boundary.
      unsigned Align = getStackAlign().value();
      Amount = (Amount + Align - 1) / Align * Align;

      if (Old.getOpcode() == IA64::ADJUSTCALLSTACKDOWN) {
        BuildMI(MBB, I, DL, TII->get(IA64::ADDIMM22), IA64::r12)
            .addReg(IA64::r12)
            .addImm(-(int64_t)Amount);
      } else {
        assert(Old.getOpcode() == IA64::ADJUSTCALLSTACKUP);
        BuildMI(MBB, I, DL, TII->get(IA64::ADDIMM22), IA64::r12)
            .addReg(IA64::r12)
            .addImm(Amount);
      }
    }
  }

  return MBB.erase(I);
}

bool IA64FrameLowering::spillCalleeSavedRegisters(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
    ArrayRef<CalleeSavedInfo> CSI, const TargetRegisterInfo *TRI) const {
  const TargetInstrInfo *TII = MBB.getParent()->getSubtarget().getInstrInfo();
  for (const CalleeSavedInfo &CS : CSI) {
    MCRegister Reg = CS.getReg();
    const TargetRegisterClass *RC = TRI->getMinimalPhysRegClass(Reg);
    TII->storeRegToStackSlot(MBB, MI, Reg, /*isKill=*/true, CS.getFrameIdx(),
                             RC, Register());
    // The store is the last instruction before MI: mark it as frame setup.
    std::prev(MI)->setFlag(MachineInstr::FrameSetup);
  }
  return true;
}
