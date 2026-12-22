//===-- SuperHFrameLowering.h - SuperH frame lowering -----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SuperH stack frame layout.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_SUPERHFRAMELOWERING_H
#define LLVM_LIB_TARGET_SUPERH_SUPERHFRAMELOWERING_H

#include "llvm/CodeGen/TargetFrameLowering.h"

namespace llvm {

class SuperHSubtarget;

/// The SuperH frame. The stack grows down and r15 is the stack pointer. The
/// prologue pushes the callee-saved registers (mov.l rn,@-r15), then
/// subtracts the size of the local area. The frame pointer r14, when the
/// function has one, holds the stack pointer after the subtraction.
class SuperHFrameLowering : public TargetFrameLowering {
  const SuperHSubtarget &STI;

public:
  /// Make the frame lowering. The stack is aligned to 4 bytes.
  explicit SuperHFrameLowering(const SuperHSubtarget &STI);

  void emitPrologue(MachineFunction &MF, MachineBasicBlock &MBB) const override;
  void emitEpilogue(MachineFunction &MF, MachineBasicBlock &MBB) const override;

  /// Call the SH-5 incoming-argument trampoline from the prologue.
  void emitSH5IncomingArgs(MachineBasicBlock &MBB,
                           MachineBasicBlock::iterator MBBI, const DebugLoc &DL,
                           int64_t AreaOffset, uint32_t Cookie) const;

  /// Add r14 to the saved registers when the function has a frame pointer.
  void determineCalleeSaves(MachineFunction &MF, BitVector &SavedRegs,
                            RegScavenger *RS) const override;

  /// Put the save slots of the callee-saved registers in the order of the
  /// pushes, just below the incoming stack pointer.
  bool
  assignCalleeSavedSpillSlots(MachineFunction &MF,
                              const TargetRegisterInfo *TRI,
                              std::vector<CalleeSavedInfo> &CSI) const override;

  /// Push the callee-saved registers.
  bool spillCalleeSavedRegisters(MachineBasicBlock &MBB,
                                 MachineBasicBlock::iterator MI,
                                 ArrayRef<CalleeSavedInfo> CSI,
                                 const TargetRegisterInfo *TRI) const override;

  /// Pop the callee-saved registers.
  bool
  restoreCalleeSavedRegisters(MachineBasicBlock &MBB,
                              MachineBasicBlock::iterator MI,
                              MutableArrayRef<CalleeSavedInfo> CSI,
                              const TargetRegisterInfo *TRI) const override;

  /// Add an emergency spill slot for the register scavenger when the frame
  /// is too large for the @(disp,r15) forms.
  void processFunctionBeforeFrameFinalized(MachineFunction &MF,
                                           RegScavenger *RS) const override;

  /// The outgoing argument area is part of the frame, unless the frame has
  /// variable-sized objects.
  bool hasReservedCallFrame(const MachineFunction &MF) const override;

  /// Replace ADJCALLSTACKDOWN and ADJCALLSTACKUP.
  MachineBasicBlock::iterator
  eliminateCallFramePseudoInstr(MachineFunction &MF, MachineBasicBlock &MBB,
                                MachineBasicBlock::iterator I) const override;

protected:
  bool hasFPImpl(const MachineFunction &MF) const override;

private:
  /// Add Amount to the stack pointer. Scratch is a register that the
  /// sequence can change when Amount does not fit an add #imm.
  void adjustSP(MachineBasicBlock &MBB, MachineBasicBlock::iterator MBBI,
                const DebugLoc &DL, int64_t Amount, Register Scratch,
                MachineInstr::MIFlag Flag) const;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_SUPERHFRAMELOWERING_H
