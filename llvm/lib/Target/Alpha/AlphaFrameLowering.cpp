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

/// Allocate the frame, then set fp after the saves of the callee-saved
/// registers. The register save code is one store for each register, and
/// it follows the prologue.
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

  if (StackSize != 0)
    TII.addImmediate(MBB, MBBI, DL, Alpha::R30, Alpha::R30, -int64_t(StackSize),
                     MachineInstr::FrameSetup);

  if (hasFP(MF)) {
    std::advance(MBBI, MFI.getCalleeSavedInfo().size());
    BuildMI(MBB, MBBI, DL, TII.get(Alpha::BISr), Alpha::R15)
        .addReg(Alpha::R30)
        .addReg(Alpha::R30)
        .setMIFlag(MachineInstr::FrameSetup);
  }
}

/// Set sp from fp before the restores of the callee-saved registers, then
/// release the frame before the return.
void AlphaFrameLowering::emitEpilogue(MachineFunction &MF,
                                      MachineBasicBlock &MBB) const {
  MachineFrameInfo &MFI = MF.getFrameInfo();
  const auto &TII = *MF.getSubtarget<AlphaSubtarget>().getInstrInfo();
  MachineBasicBlock::iterator MBBI = MBB.getFirstTerminator();
  DebugLoc DL = MBBI != MBB.end() ? MBBI->getDebugLoc() : DebugLoc();
  uint64_t StackSize = MFI.getStackSize();

  if (hasFP(MF)) {
    MachineBasicBlock::iterator I = MBBI;
    std::advance(I, -int(MFI.getCalleeSavedInfo().size()));
    BuildMI(MBB, I, DL, TII.get(Alpha::BISr), Alpha::R30)
        .addReg(Alpha::R15)
        .addReg(Alpha::R15)
        .setMIFlag(MachineInstr::FrameDestroy);
  }
  if (StackSize != 0)
    TII.addImmediate(MBB, MBBI, DL, Alpha::R30, Alpha::R30, StackSize,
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
