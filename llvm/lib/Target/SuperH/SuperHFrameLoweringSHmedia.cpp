//===-- SuperHFrameLoweringSHmedia.cpp - SHmedia frame lowering -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the prologue and the epilogue of the SH-5 in SHmedia mode
// (see SuperHSHmediaFrameLowering in SuperHFrameLowering.h).
//
// The prologue and the epilogue do not give CFI yet: the DWARF numbers of
// r16-r63 are for a later change.
//
//===----------------------------------------------------------------------===//

#include "SuperHFrameLowering.h"
#include "SuperHInstrInfo.h"
#include "SuperHSubtarget.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/RegisterScavenging.h"

using namespace llvm;

/// Add Amount to r15. An amount that fits addi.l (10 bits) is one
/// instruction. A larger amount is a constant in r1 and an add.l when UseR1
/// is true, else a sequence of addi.l steps.
///
/// \param MBB, MBBI  The insertion point.
/// \param Amount  The number of bytes to add (negative to allocate).
/// \param UseR1  True if r1 is free at the insertion point.
/// \param Flag  The flag of the new instructions (frame setup or destroy).
void SuperHSHmediaFrameLowering::adjustStack(MachineBasicBlock &MBB,
                                             MachineBasicBlock::iterator MBBI,
                                             const DebugLoc &DL, int64_t Amount,
                                             bool UseR1,
                                             MachineInstr::MIFlag Flag) const {
  const SuperHInstrInfo &TII = *STI.getInstrInfo();
  if (Amount != 0 && !isInt<10>(Amount) && UseR1) {
    TII.loadSMImmediate(MBB, MBBI, DL, SH::R1, Amount, Flag);
    BuildMI(MBB, MBBI, DL, TII.get(SH::SM_ADD_L), SH::R15)
        .addReg(SH::R15)
        .addReg(SH::R1, RegState::Kill)
        .setMIFlag(Flag);
    return;
  }
  while (Amount != 0) {
    // The largest step keeps the stack aligned to 8 bytes.
    int64_t Step = std::clamp<int64_t>(Amount, -512, 504);
    BuildMI(MBB, MBBI, DL, TII.get(SH::SM_ADDI_L), SH::R15)
        .addReg(SH::R15)
        .addImm(Step)
        .setMIFlag(Flag);
    Amount -= Step;
  }
}

/// Emit the prologue: allocate the frame, then (after the stores of the
/// callee-saved registers) set the frame pointer. The frame size is a
/// multiple of 8, also in a leaf function: ld.q and st.q need 8-byte
/// aligned addresses, and the stack slots are aligned from the incoming
/// stack pointer. The frame indexes are replaced after this.
void SuperHSHmediaFrameLowering::emitPrologue(MachineFunction &MF,
                                              MachineBasicBlock &MBB) const {
  const SuperHInstrInfo &TII = *STI.getInstrInfo();
  MachineFrameInfo &MFI = MF.getFrameInfo();
  MFI.setStackSize(alignTo(MFI.getStackSize(), getStackAlign()));
  MachineBasicBlock::iterator MBBI = MBB.begin();
  DebugLoc DL;
  adjustStack(MBB, MBBI, DL, -(int64_t)MFI.getStackSize(),
              /*UseR1=*/true, MachineInstr::FrameSetup);

  // Go past the stores of the callee-saved registers.
  while (MBBI != MBB.end() && MBBI->getFlag(MachineInstr::FrameSetup))
    ++MBBI;
  if (hasFP(MF))
    BuildMI(MBB, MBBI, DL, TII.get(SH::SM_ADD), SH::R14)
        .addReg(SH::R15)
        .addReg(SH::R63)
        .setMIFlag(MachineInstr::FrameSetup);
}

/// Emit the epilogue. With a frame pointer, r15 gets r14 before the loads
/// of the callee-saved registers (they use r15). After the loads, free the
/// frame.
void SuperHSHmediaFrameLowering::emitEpilogue(MachineFunction &MF,
                                              MachineBasicBlock &MBB) const {
  const SuperHInstrInfo &TII = *STI.getInstrInfo();
  MachineBasicBlock::iterator Term = MBB.getFirstTerminator();
  DebugLoc DL = Term != MBB.end() ? Term->getDebugLoc() : DebugLoc();

  if (hasFP(MF)) {
    // Go back before the loads of the callee-saved registers.
    MachineBasicBlock::iterator MBBI = Term;
    while (MBBI != MBB.begin() &&
           std::prev(MBBI)->getFlag(MachineInstr::FrameDestroy))
      --MBBI;
    BuildMI(MBB, MBBI, DL, TII.get(SH::SM_ADD), SH::R15)
        .addReg(SH::R14)
        .addReg(SH::R63)
        .setMIFlag(MachineInstr::FrameDestroy);
  }
  // r1 is not the result register (r2), so the epilogue can change it.
  adjustStack(MBB, MBB.getFirstTerminator(), DL,
              MF.getFrameInfo().getStackSize(), /*UseR1=*/true,
              MachineInstr::FrameDestroy);
}

/// Find the callee-saved registers to save. The call-preserved mask
/// (CSR_SuperH_SHmedia_Call) does not keep r10-r14, because GCC keeps only
/// their low 32 bits. Thus the generic rules save them in each function that
/// makes a call. Save them only when an instruction of the function writes
/// them.
void SuperHSHmediaFrameLowering::determineCalleeSaves(MachineFunction &MF,
                                                      BitVector &SavedRegs,
                                                      RegScavenger *RS) const {
  SuperHFrameLowering::determineCalleeSaves(MF, SavedRegs, RS);
  const MachineRegisterInfo &MRI = MF.getRegInfo();
  for (MCRegister R : {SH::R10, SH::R11, SH::R12, SH::R13, SH::R14})
    if (SavedRegs.test(R) && !(R == SH::R14 && hasFP(MF)) && MRI.def_empty(R))
      SavedRegs.reset(R);
}

/// Store the callee-saved registers in their slots.
bool SuperHSHmediaFrameLowering::spillCalleeSavedRegisters(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
    ArrayRef<CalleeSavedInfo> CSI, const TargetRegisterInfo *TRI) const {
  const SuperHInstrInfo &TII = *STI.getInstrInfo();
  MachineRegisterInfo &MRI = MBB.getParent()->getRegInfo();
  for (const CalleeSavedInfo &I : CSI) {
    MCRegister Reg = I.getReg();
    if (!MRI.isLiveIn(Reg))
      MBB.addLiveIn(Reg);
    TII.storeRegToStackSlot(MBB, MI, Reg, true, I.getFrameIdx(),
                            SuperHInstrInfo::getSMRegClass(Reg), Register(),
                            MachineInstr::FrameSetup);
  }
  return true;
}

/// Load the callee-saved registers from their slots.
bool SuperHSHmediaFrameLowering::restoreCalleeSavedRegisters(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
    MutableArrayRef<CalleeSavedInfo> CSI, const TargetRegisterInfo *TRI) const {
  const SuperHInstrInfo &TII = *STI.getInstrInfo();
  for (const CalleeSavedInfo &I : CSI)
    TII.loadRegFromStackSlot(MBB, MI, I.getReg(), I.getFrameIdx(),
                             SuperHInstrInfo::getSMRegClass(I.getReg()),
                             Register(), 0, MachineInstr::FrameDestroy);
  return true;
}

/// Return the offset of FI. The generic offset is from r15 after the
/// prologue, which is also r14 when the function has a frame pointer.
StackOffset SuperHSHmediaFrameLowering::getFrameIndexReference(
    const MachineFunction &MF, int FI, Register &FrameReg) const {
  StackOffset Offset =
      TargetFrameLowering::getFrameIndexReference(MF, FI, FrameReg);
  for (const CalleeSavedInfo &I : MF.getFrameInfo().getCalleeSavedInfo())
    if (I.getFrameIdx() == FI)
      FrameReg = SH::R15;
  return Offset;
}

/// Add an emergency spill slot when the frame is larger than the
/// displacement of ld.b and st.b (512 bytes). Then frame index elimination
/// can need a register for an address.
void SuperHSHmediaFrameLowering::processFunctionBeforeFrameFinalized(
    MachineFunction &MF, RegScavenger *RS) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  if (RS && MFI.estimateStackSize(MF) > 500)
    RS->addScavengingFrameIndex(MFI.CreateSpillStackObject(8, Align(8)));
}

/// Replace ADJCALLSTACKDOWN and ADJCALLSTACKUP. When the call frame is not
/// reserved, they change r15 with addi.l steps.
MachineBasicBlock::iterator
SuperHSHmediaFrameLowering::eliminateCallFramePseudoInstr(
    MachineFunction &MF, MachineBasicBlock &MBB,
    MachineBasicBlock::iterator I) const {
  const SuperHInstrInfo &TII = *STI.getInstrInfo();
  if (!hasReservedCallFrame(MF)) {
    int64_t Amount = alignTo(I->getOperand(0).getImm(), getStackAlign());
    if (I->getOpcode() == TII.getCallFrameDestroyOpcode())
      Amount -= I->getOperand(1).getImm();
    else
      Amount = -Amount;
    adjustStack(MBB, I, I->getDebugLoc(), Amount, /*UseR1=*/false,
                MachineInstr::NoFlags);
  }
  return MBB.erase(I);
}
