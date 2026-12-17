//===-- AlphaFrameLowering.h - Alpha frame lowering -------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the stack frame of the Alpha code generator.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_ALPHA_ALPHAFRAMELOWERING_H
#define LLVM_LIB_TARGET_ALPHA_ALPHAFRAMELOWERING_H

#include "llvm/CodeGen/TargetFrameLowering.h"

namespace llvm {

class AlphaSubtarget;

/// The Alpha stack frame. The stack grows down and sp is 16-byte aligned.
/// From the top of the frame to sp:
///   the stack arguments of the caller (above the frame);
///   the save slots of the callee-saved registers;
///   the local variables and the spill slots;
///   the outgoing stack arguments (at sp).
/// A function with a frame pointer sets fp to sp after the prologue.
class AlphaFrameLowering : public TargetFrameLowering {
public:
  /// Make the frame lowering.
  explicit AlphaFrameLowering(const AlphaSubtarget &STI);

  /// Allocate the frame, save the callee-saved registers and set fp.
  void emitPrologue(MachineFunction &MF, MachineBasicBlock &MBB) const override;

  /// Restore sp from fp, restore the callee-saved registers and release the
  /// frame.
  void emitEpilogue(MachineFunction &MF, MachineBasicBlock &MBB) const override;

  /// Add fp to the saved registers if the function has a frame pointer.
  void determineCalleeSaves(MachineFunction &MF, BitVector &SavedRegs,
                            RegScavenger *RS) const override;

  /// Return true if the frame includes the outgoing argument area.
  bool hasReservedCallFrame(const MachineFunction &MF) const override;

  /// Replace ADJCALLSTACKDOWN and ADJCALLSTACKUP. Without a reserved call
  /// frame, they move sp.
  MachineBasicBlock::iterator
  eliminateCallFramePseudoInstr(MachineFunction &MF, MachineBasicBlock &MBB,
                                MachineBasicBlock::iterator I) const override;

protected:
  /// Return true if the function must keep a frame pointer.
  bool hasFPImpl(const MachineFunction &MF) const override;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_ALPHA_ALPHAFRAMELOWERING_H
