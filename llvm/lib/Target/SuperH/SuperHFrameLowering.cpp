//===-- SuperHFrameLowering.cpp - SuperH frame lowering -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SuperH prologue and epilogue. The frame is, from the
// incoming stack pointer down:
//
//   incoming arguments        (at the incoming r15 and up)
//   callee-saved registers    (pushed with mov.l rn,@-r15)
//   local variables and spill slots
//   outgoing arguments        (at r15 and up)
//
// The frame pointer r14, when the function has one, holds r15 after the
// prologue.
//
//===----------------------------------------------------------------------===//

#include "SuperHFrameLowering.h"
#include "SuperHInstrInfo.h"
#include "SuperHMachineFunctionInfo.h"
#include "SuperHSubtarget.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineModuleInfo.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/RegisterScavenging.h"
#include "llvm/MC/MCDwarf.h"
#include "llvm/Target/TargetMachine.h"
#include "llvm/Target/TargetOptions.h"

using namespace llvm;

/// Make the frame lowering. The stack is aligned to 4 bytes, or to 8 bytes
/// with the SH-5 ABI.
SuperHFrameLowering::SuperHFrameLowering(const SuperHSubtarget &STI)
    : TargetFrameLowering(StackGrowsDown, Align(STI.hasSH5() ? 8 : 4), 0),
      STI(STI) {}

/// Make the frame lowering of the subtarget.
std::unique_ptr<SuperHFrameLowering>
SuperHFrameLowering::create(const SuperHSubtarget &STI) {
  if (STI.inSHmedia())
    return std::make_unique<SuperHSHmediaFrameLowering>(STI);
  return std::make_unique<SuperHFrameLowering>(STI);
}

/// Return true if the function must keep a frame pointer.
bool SuperHFrameLowering::hasFPImpl(const MachineFunction &MF) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  return MF.disableFramePointerElim() || MFI.hasVarSizedObjects() ||
         MFI.isFrameAddressTaken();
}

/// The outgoing argument area is part of the frame, unless the frame has
/// variable-sized objects.
bool SuperHFrameLowering::hasReservedCallFrame(
    const MachineFunction &MF) const {
  return !MF.getFrameInfo().hasVarSizedObjects();
}

/// Add Amount to the stack pointer. If Amount does not fit two add #imm
/// instructions, load it into Scratch first.
void SuperHFrameLowering::adjustSP(MachineBasicBlock &MBB,
                                   MachineBasicBlock::iterator MBBI,
                                   const DebugLoc &DL, int64_t Amount,
                                   Register Scratch,
                                   MachineInstr::MIFlag Flag) const {
  const SuperHInstrInfo &TII = *STI.getInstrInfo();
  if (Amount == 0)
    return;
  if (Amount >= -256 && Amount <= 254) {
    while (Amount != 0) {
      int64_t Step = std::clamp<int64_t>(Amount, -128, 127);
      BuildMI(MBB, MBBI, DL, TII.get(SH::ADDri), SH::R15)
          .addReg(SH::R15)
          .addImm(Step)
          .setMIFlag(Flag);
      Amount -= Step;
    }
    return;
  }
  TII.loadImmediate(MBB, MBBI, DL, Scratch, Amount, Flag);
  BuildMI(MBB, MBBI, DL, TII.get(SH::ADDrr), SH::R15)
      .addReg(SH::R15)
      .addReg(Scratch, RegState::Kill)
      .setMIFlag(Flag);
}

/// Emit a CFI instruction.
static void emitCFI(MachineBasicBlock &MBB, MachineBasicBlock::iterator MBBI,
                    const DebugLoc &DL, const TargetInstrInfo &TII,
                    const MCCFIInstruction &Inst) {
  MachineFunction &MF = *MBB.getParent();
  unsigned Index = MF.addFrameInst(Inst);
  BuildMI(MBB, MBBI, DL, TII.get(TargetOpcode::CFI_INSTRUCTION))
      .addCFIIndex(Index)
      .setMIFlag(MachineInstr::FrameSetup);
}

/// Emit the prologue. The callee-saved registers are already pushed
/// (spillCalleeSavedRegisters). Subtract the size of the local area and set
/// the frame pointer.
void SuperHFrameLowering::emitPrologue(MachineFunction &MF,
                                       MachineBasicBlock &MBB) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  const SuperHInstrInfo &TII = *STI.getInstrInfo();
  const MCRegisterInfo *MRI = MF.getContext().getRegisterInfo();
  auto *FuncInfo = MF.getInfo<SuperHFunctionInfo>();
  MachineBasicBlock::iterator MBBI = MBB.begin();
  DebugLoc DL;
  bool NeedsCFI = MF.needsFrameMoves();
  unsigned VASize = FuncInfo->getVarArgsAreaSize();

  // The save area of the unnamed argument registers is above the pushed
  // registers.
  adjustSP(MBB, MBBI, DL, -(int64_t)VASize, SH::R1, MachineInstr::FrameSetup);

  // Go past the pushes of the callee-saved registers.
  while (MBBI != MBB.end() && MBBI->getFlag(MachineInstr::FrameSetup))
    ++MBBI;

  uint64_t StackSize = MFI.getStackSize();
  unsigned CSSize = FuncInfo->getCalleeSavedSize() + VASize;

  if (NeedsCFI && CSSize != 0) {
    emitCFI(MBB, MBBI, DL, TII,
            MCCFIInstruction::cfiDefCfaOffset(nullptr, CSSize));
    for (const CalleeSavedInfo &I : MFI.getCalleeSavedInfo()) {
      int64_t Offset = MFI.getObjectOffset(I.getFrameIdx());
      unsigned DReg = MRI->getDwarfRegNum(I.getReg(), true);
      emitCFI(MBB, MBBI, DL, TII,
              MCCFIInstruction::createOffset(nullptr, DReg, Offset));
    }
  }

  // r1 is not an argument register, so the prologue can change it.
  adjustSP(MBB, MBBI, DL, -(int64_t)(StackSize - CSSize), SH::R1,
           MachineInstr::FrameSetup);
  if (NeedsCFI && StackSize != CSSize)
    emitCFI(MBB, MBBI, DL, TII,
            MCCFIInstruction::cfiDefCfaOffset(nullptr, StackSize));

  if (hasFP(MF)) {
    BuildMI(MBB, MBBI, DL, TII.get(SH::MOVrr), SH::R14)
        .addReg(SH::R15)
        .setMIFlag(MachineInstr::FrameSetup);
    if (NeedsCFI)
      emitCFI(MBB, MBBI, DL, TII,
              MCCFIInstruction::createDefCfaRegister(
                  nullptr, MRI->getDwarfRegNum(SH::R14, true)));
  }

  if (uint32_t Cookie = FuncInfo->getSH5IncomingCookie())
    emitSH5IncomingArgs(MBB, MBBI, DL, StackSize - VASize, Cookie);
}

/// Call the SH-5 incoming-argument trampoline: MACL is the save area (at
/// AreaOffset from r15), MACH is the cookie. The trampoline stores the
/// 64-bit argument registers in the area before the body reads them.
void SuperHFrameLowering::emitSH5IncomingArgs(MachineBasicBlock &MBB,
                                              MachineBasicBlock::iterator MBBI,
                                              const DebugLoc &DL,
                                              int64_t AreaOffset,
                                              uint32_t Cookie) const {
  const SuperHInstrInfo &TII = *STI.getInstrInfo();
  auto F = MachineInstr::FrameSetup;
  // r0 is not an argument register.
  TII.addFrameOffset(MBB, MBBI, DL, SH::R0, SH::R15, AreaOffset);
  MBB.back().setFlag(F);
  BuildMI(MBB, MBBI, DL, TII.get(SH::MACL_LD))
      .addReg(SH::R0, RegState::Kill)
      .setMIFlag(F);
  TII.loadImmediate(MBB, MBBI, DL, SH::R0, SignExtend64<32>(Cookie), F);
  BuildMI(MBB, MBBI, DL, TII.get(SH::MACH_LD))
      .addReg(SH::R0, RegState::Kill)
      .setMIFlag(F);
  TII.loadSymbolAddress(MBB, MBBI, DL, SH::R0, "__GCC_shcompact_incoming_args",
                        F);
  // The trampoline changes r2-r9 and the area; it keeps all the other
  // registers except r0, MACH, MACL and PR.
  auto Call = BuildMI(MBB, MBBI, DL, TII.get(SH::JSR))
                  .addReg(SH::R0, RegState::Kill)
                  .setMIFlag(F);
  for (MCPhysReg R :
       {SH::R2, SH::R3, SH::R4, SH::R5, SH::R6, SH::R7, SH::R8, SH::R9}) {
    Call.addReg(R, RegState::Implicit);
    Call.addReg(R, RegState::ImplicitDefine);
  }
  Call.addReg(SH::MACH, RegState::Implicit | RegState::Kill);
  Call.addReg(SH::MACL, RegState::Implicit | RegState::Kill);
}

/// Emit the epilogue: restore the stack pointer to the pushed registers.
/// The pops (restoreCalleeSavedRegisters) follow.
void SuperHFrameLowering::emitEpilogue(MachineFunction &MF,
                                       MachineBasicBlock &MBB) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  const SuperHInstrInfo &TII = *STI.getInstrInfo();
  auto *FuncInfo = MF.getInfo<SuperHFunctionInfo>();
  MachineBasicBlock::iterator MBBI = MBB.getFirstTerminator();
  DebugLoc DL = MBBI != MBB.end() ? MBBI->getDebugLoc() : DebugLoc();

  // Go back before the pops of the callee-saved registers.
  while (MBBI != MBB.begin() &&
         std::prev(MBBI)->getFlag(MachineInstr::FrameDestroy))
    --MBBI;

  uint64_t StackSize = MFI.getStackSize();
  unsigned VASize = FuncInfo->getVarArgsAreaSize();
  unsigned CSSize = FuncInfo->getCalleeSavedSize() + VASize;

  // The scratch register: r0 and r1 hold the result, so r3 is free. On the
  // SH-5, r2 and r3 hold the result and r0 holds the address of the return
  // trampoline, so r1 is free.
  Register Scratch = STI.hasSH5() ? SH::R1 : SH::R3;

  // Free the save area of the unnamed argument registers after the pops.
  adjustSP(MBB, MBB.getFirstTerminator(), DL, VASize, Scratch,
           MachineInstr::FrameDestroy);

  if (hasFP(MF))
    BuildMI(MBB, MBBI, DL, TII.get(SH::MOVrr), SH::R15)
        .addReg(SH::R14)
        .setMIFlag(MachineInstr::FrameDestroy);
  adjustSP(MBB, MBBI, DL, StackSize - CSSize, Scratch,
           MachineInstr::FrameDestroy);
}

/// Add r14 to the saved registers when the function has a frame pointer.
void SuperHFrameLowering::determineCalleeSaves(MachineFunction &MF,
                                               BitVector &SavedRegs,
                                               RegScavenger *RS) const {
  TargetFrameLowering::determineCalleeSaves(MF, SavedRegs, RS);
  if (hasFP(MF))
    SavedRegs.set(SH::R14);
  // The prologue calls the SH-5 incoming-argument trampoline.
  if (MF.getInfo<SuperHFunctionInfo>()->getSH5IncomingCookie())
    SavedRegs.set(SH::PR);
}

/// Put the save slots in the order of the pushes, from the incoming stack
/// pointer down. Each register takes 4 bytes.
bool SuperHFrameLowering::assignCalleeSavedSpillSlots(
    MachineFunction &MF, const TargetRegisterInfo *TRI,
    std::vector<CalleeSavedInfo> &CSI) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  auto *FuncInfo = MF.getInfo<SuperHFunctionInfo>();
  int64_t Start = -(int64_t)FuncInfo->getVarArgsAreaSize();
  int64_t Offset = Start;
  for (CalleeSavedInfo &I : CSI) {
    Offset -= 4;
    I.setFrameIdx(MFI.CreateFixedSpillStackObject(4, Offset));
  }
  FuncInfo->setCalleeSavedSize(Start - Offset);
  return true;
}

/// Push the callee-saved registers, in the order of CSI.
bool SuperHFrameLowering::spillCalleeSavedRegisters(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
    ArrayRef<CalleeSavedInfo> CSI, const TargetRegisterInfo *TRI) const {
  const SuperHInstrInfo &TII = *STI.getInstrInfo();
  MachineRegisterInfo &MRI = MBB.getParent()->getRegInfo();
  DebugLoc DL;
  for (const CalleeSavedInfo &I : CSI) {
    MCRegister Reg = I.getReg();
    if (!MRI.isLiveIn(Reg))
      MBB.addLiveIn(Reg);
    TII.pushRegister(MBB, MI, DL, Reg);
  }
  return true;
}

/// Pop the callee-saved registers, in the reverse order of CSI.
bool SuperHFrameLowering::restoreCalleeSavedRegisters(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
    MutableArrayRef<CalleeSavedInfo> CSI, const TargetRegisterInfo *TRI) const {
  const SuperHInstrInfo &TII = *STI.getInstrInfo();
  DebugLoc DL = MI != MBB.end() ? MI->getDebugLoc() : DebugLoc();
  for (const CalleeSavedInfo &I : llvm::reverse(CSI))
    TII.popRegister(MBB, MI, DL, I.getReg());
  return true;
}

/// Return true if frame index elimination of MI needs a free register at
/// every offset.
static bool alwaysNeedsScratch(const MachineInstr &MI) {
  switch (MI.getOpcode()) {
  case SH::FLOAD_D:
  case SH::FSTORE_D:
  case SH::FPUL_LOAD:
  case SH::FPUL_STORE:
  case SH::FMOVS_LD:
  case SH::FMOVS_ST:
    return true;
  default:
    return false;
  }
}

/// Add an emergency spill slot for the register scavenger if frame index
/// elimination can need a free register.
void SuperHFrameLowering::processFunctionBeforeFrameFinalized(
    MachineFunction &MF, RegScavenger *RS) const {
  if (!RS)
    return;
  MachineFrameInfo &MFI = MF.getFrameInfo();
  bool NeedScratch = MFI.estimateStackSize(MF) > 56;
  for (const MachineBasicBlock &MBB : MF) {
    for (const MachineInstr &MI : MBB) {
      if (NeedScratch)
        break;
      if (alwaysNeedsScratch(MI) &&
          llvm::any_of(MI.operands(),
                       [](const MachineOperand &MO) { return MO.isFI(); }))
        NeedScratch = true;
    }
  }
  if (NeedScratch)
    RS->addScavengingFrameIndex(MFI.CreateSpillStackObject(4, Align(4)));
}

/// Replace ADJCALLSTACKDOWN and ADJCALLSTACKUP. When the call frame is not
/// reserved, they change the stack pointer. The steps are add #imm
/// instructions, so no register is necessary.
MachineBasicBlock::iterator SuperHFrameLowering::eliminateCallFramePseudoInstr(
    MachineFunction &MF, MachineBasicBlock &MBB,
    MachineBasicBlock::iterator I) const {
  const SuperHInstrInfo &TII = *STI.getInstrInfo();
  if (!hasReservedCallFrame(MF)) {
    int64_t Amount = I->getOperand(0).getImm();
    if (Amount != 0) {
      Amount = alignTo(Amount, getStackAlign());
      if (I->getOpcode() == TII.getCallFrameDestroyOpcode())
        Amount -= I->getOperand(1).getImm();
      else
        Amount = -Amount;
      DebugLoc DL = I->getDebugLoc();
      while (Amount != 0) {
        int64_t Step = std::clamp<int64_t>(Amount, -128, 127);
        BuildMI(MBB, I, DL, TII.get(SH::ADDri), SH::R15)
            .addReg(SH::R15)
            .addImm(Step);
        Amount -= Step;
      }
    }
  }
  return MBB.erase(I);
}
