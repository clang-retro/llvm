//===-- AlphaFrameLowering.cpp - Alpha frame lowering ---------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "AlphaFrameLowering.h"
#include "AlphaInstrInfo.h"
#include "AlphaSubtarget.h"
#include "llvm/ADT/BitVector.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCDwarf.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/Target/TargetOptions.h"

using namespace llvm;

/// Make the frame lowering. The stack grows down and sp is 16-byte aligned.
AlphaFrameLowering::AlphaFrameLowering(const AlphaSubtarget &STI)
    : TargetFrameLowering(StackGrowsDown, Align(16), 0) {}

/// Return true if the function must keep a frame pointer: the options ask
/// for one, or sp moves in the body.
bool AlphaFrameLowering::hasFPImpl(const MachineFunction &MF) const {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  return MF.disableFramePointerElim() || MFI.hasVarSizedObjects() ||
         MFI.isFrameAddressTaken();
}

/// Return true if the frame includes the outgoing argument area. Then the
/// calls do not move sp.
bool AlphaFrameLowering::hasReservedCallFrame(const MachineFunction &MF) const {
  return !MF.getFrameInfo().hasVarSizedObjects();
}

/// Add fp to the saved registers if the function has a frame pointer.
void AlphaFrameLowering::determineCalleeSaves(MachineFunction &MF,
                                              BitVector &SavedRegs,
                                              RegScavenger *RS) const {
  TargetFrameLowering::determineCalleeSaves(MF, SavedRegs, RS);
  if (hasFP(MF))
    SavedRegs.set(Alpha::R15);
}

uint64_t AlphaFrameLowering::getCalleeSavedAreaSize(const MachineFunction &MF) {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  int64_t Size = 0;
  for (const CalleeSavedInfo &CSI : MFI.getCalleeSavedInfo())
    Size = std::max(Size, -MFI.getObjectOffset(CSI.getFrameIdx()));
  return alignTo(uint64_t(Size), Align(16));
}

bool AlphaFrameLowering::isSplitFrame(const MachineFunction &MF) {
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  return !MFI.getCalleeSavedInfo().empty() &&
         !isInt<16>(int64_t(MFI.getStackSize()));
}

/// Set Flag on the Count instructions that start at I, and return the
/// iterator after them. These are the saves or the restores of the
/// callee-saved registers: one instruction for each register.
static MachineBasicBlock::iterator markInstructions(
    MachineBasicBlock::iterator I, size_t Count, MachineInstr::MIFlag Flag) {
  for (size_t N = 0; N != Count; ++N, ++I)
    I->setFlag(Flag);
  return I;
}

/// The page size of Windows NT on the Alpha.
static constexpr uint64_t PageSize = 8192;

/// Touch each page of a frame of StackSize bytes below sp, from the top
/// page down, before the prologue moves sp. Windows NT commits the stack
/// one guard page at a time, so a frame that is larger than a page must
/// not skip the guard page. The probes use at as the address, so the
/// unwinder does not see them as saves.
static void emitStackProbes(MachineBasicBlock &MBB,
                            MachineBasicBlock::iterator MBBI,
                            const DebugLoc &DL, const AlphaInstrInfo &TII,
                            uint64_t StackSize) {
  Register Base = Alpha::R30;
  for (uint64_t Page = 1; Page * PageSize < StackSize; ++Page) {
    BuildMI(MBB, MBBI, DL, TII.get(Alpha::LDA), Alpha::R28)
        .addImm(-int64_t(PageSize))
        .addReg(Base)
        .setMIFlag(MachineInstr::FrameSetup);
    BuildMI(MBB, MBBI, DL, TII.get(Alpha::STQ))
        .addReg(Alpha::R31)
        .addImm(0)
        .addReg(Alpha::R28)
        .setMIFlag(MachineInstr::FrameSetup);
    Base = Alpha::R28;
  }
}

/// Add the CFI instruction Inst before MBBI, as part of the prologue.
static void emitCFI(MachineBasicBlock &MBB, MachineBasicBlock::iterator MBBI,
                    const DebugLoc &DL, const AlphaInstrInfo &TII,
                    const MCCFIInstruction &Inst) {
  unsigned Index = MBB.getParent()->addFrameInst(Inst);
  BuildMI(MBB, MBBI, DL, TII.get(TargetOpcode::CFI_INSTRUCTION))
      .addCFIIndex(Index)
      .setMIFlag(MachineInstr::FrameSetup);
}

/// Probe the pages of a large frame, allocate the frame (in two steps for
/// a split frame), mark the saves of the callee-saved registers as part of
/// the prologue, then set fp. When the function needs unwind tables, CFI
/// instructions follow each step: the CFA is sp plus the allocated size, and
/// then fp plus the frame size.
void AlphaFrameLowering::emitPrologue(MachineFunction &MF,
                                      MachineBasicBlock &MBB) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  const auto &TII = *MF.getSubtarget<AlphaSubtarget>().getInstrInfo();
  MachineBasicBlock::iterator MBBI = MBB.begin();
  DebugLoc DL;

  uint64_t StackSize = alignTo(MFI.getStackSize(), getStackAlign());
  MFI.setStackSize(StackSize);
  if (StackSize == 0 && !hasFP(MF))
    return;

  const MCRegisterInfo *MRI = MF.getContext().getRegisterInfo();
  bool NeedsCFI = MF.needsFrameMoves();
  emitStackProbes(MBB, MBBI, DL, TII, StackSize);
  bool Split = isSplitFrame(MF);
  uint64_t First = Split ? getCalleeSavedAreaSize(MF) : StackSize;
  if (First != 0) {
    TII.addImmediate(MBB, MBBI, DL, Alpha::R30, Alpha::R30, -int64_t(First),
                     MachineInstr::FrameSetup);
    if (NeedsCFI)
      emitCFI(MBB, MBBI, DL, TII,
              MCCFIInstruction::cfiDefCfaOffset(nullptr, First));
  }
  MBBI = markInstructions(MBBI, MFI.getCalleeSavedInfo().size(),
                          MachineInstr::FrameSetup);
  if (NeedsCFI)
    for (const CalleeSavedInfo &I : MFI.getCalleeSavedInfo())
      emitCFI(MBB, MBBI, DL, TII,
              MCCFIInstruction::createOffset(
                  nullptr, MRI->getDwarfRegNum(I.getReg(), true),
                  MFI.getObjectOffset(I.getFrameIdx())));
  if (Split) {
    TII.addImmediate(MBB, MBBI, DL, Alpha::R30, Alpha::R30,
                     -int64_t(StackSize - First), MachineInstr::FrameSetup);
    if (NeedsCFI)
      emitCFI(MBB, MBBI, DL, TII,
              MCCFIInstruction::cfiDefCfaOffset(nullptr, StackSize));
  }

  if (hasFP(MF)) {
    BuildMI(MBB, MBBI, DL, TII.get(Alpha::BISr), Alpha::R15)
        .addReg(Alpha::R30)
        .addReg(Alpha::R30)
        .setMIFlag(MachineInstr::FrameSetup);
    if (NeedsCFI)
      emitCFI(MBB, MBBI, DL, TII,
              MCCFIInstruction::createDefCfaRegister(
                  nullptr, MRI->getDwarfRegNum(Alpha::R15, true)));
  }
}

/// Set sp from fp, release the part of a split frame below the save area,
/// restore the callee-saved registers, then release the rest of the frame.
void AlphaFrameLowering::emitEpilogue(MachineFunction &MF,
                                      MachineBasicBlock &MBB) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  const auto &TII = *MF.getSubtarget<AlphaSubtarget>().getInstrInfo();
  MachineBasicBlock::iterator MBBI = MBB.getFirstTerminator();
  DebugLoc DL = MBBI != MBB.end() ? MBBI->getDebugLoc() : DebugLoc();
  uint64_t StackSize = MFI.getStackSize();
  bool Split = isSplitFrame(MF);
  uint64_t Last = Split ? getCalleeSavedAreaSize(MF) : StackSize;

  MachineBasicBlock::iterator Restores = MBBI;
  std::advance(Restores, -int(MFI.getCalleeSavedInfo().size()));
  markInstructions(Restores, MFI.getCalleeSavedInfo().size(),
                   MachineInstr::FrameDestroy);
  if (hasFP(MF))
    BuildMI(MBB, Restores, DL, TII.get(Alpha::BISr), Alpha::R30)
        .addReg(Alpha::R15)
        .addReg(Alpha::R15)
        .setMIFlag(MachineInstr::FrameDestroy);
  if (Split)
    TII.addImmediate(MBB, Restores, DL, Alpha::R30, Alpha::R30,
                     int64_t(StackSize - Last), MachineInstr::FrameDestroy);
  if (Last != 0)
    TII.addImmediate(MBB, MBBI, DL, Alpha::R30, Alpha::R30, int64_t(Last),
                     MachineInstr::FrameDestroy);
}

/// Replace ADJCALLSTACKDOWN and ADJCALLSTACKUP. Without a reserved call
/// frame, they move sp by the aligned size of the outgoing arguments.
MachineBasicBlock::iterator AlphaFrameLowering::eliminateCallFramePseudoInstr(
    MachineFunction &MF, MachineBasicBlock &MBB,
    MachineBasicBlock::iterator I) const {
  if (!hasReservedCallFrame(MF)) {
    int64_t Amount = alignTo(I->getOperand(0).getImm(), getStackAlign());
    if (I->getOpcode() == Alpha::ADJCALLSTACKDOWN)
      Amount = -Amount;
    if (Amount != 0)
      MF.getSubtarget<AlphaSubtarget>().getInstrInfo()->addImmediate(
          MBB, I, I->getDebugLoc(), Alpha::R30, Alpha::R30, Amount);
  }
  return MBB.erase(I);
}
