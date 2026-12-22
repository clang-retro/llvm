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
#include <memory>

namespace llvm {

class SuperHSubtarget;

/// The SuperH frame. The stack grows down and r15 is the stack pointer. The
/// prologue pushes the callee-saved registers (mov.l rn,@-r15), then
/// subtracts the size of the local area. The frame pointer r14, when the
/// function has one, holds the stack pointer after the subtraction.
class SuperHFrameLowering : public TargetFrameLowering {
protected:
  const SuperHSubtarget &STI;

public:
  /// Make the frame lowering. The stack is aligned to 4 bytes.
  explicit SuperHFrameLowering(const SuperHSubtarget &STI);

  /// Make the frame lowering of the subtarget: SuperHSHmediaFrameLowering
  /// in SHmedia mode, else SuperHFrameLowering.
  static std::unique_ptr<SuperHFrameLowering>
  create(const SuperHSubtarget &STI);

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

/// The frame of the SH-5 in SHmedia mode. The frame is, from the incoming
/// stack pointer down:
///
///   incoming arguments        (at the incoming r15 and up)
///   callee-saved registers    (st.q, 8 bytes each, with the local area)
///   local variables and spill slots
///   outgoing arguments        (at r15 and up)
///
/// The prologue subtracts the frame size from r15 first, then stores the
/// callee-saved registers. The frame pointer r14, when the function has
/// one, holds r15 after the prologue.
class SuperHSHmediaFrameLowering : public SuperHFrameLowering {
public:
  explicit SuperHSHmediaFrameLowering(const SuperHSubtarget &STI)
      : SuperHFrameLowering(STI) {}

  void emitPrologue(MachineFunction &MF, MachineBasicBlock &MBB) const override;
  void emitEpilogue(MachineFunction &MF, MachineBasicBlock &MBB) const override;

  /// Find the callee-saved registers that the function changes. A call
  /// does not count for r10-r14: each callee keeps their low 32 bits, which
  /// is all that the caller of this function expects.
  void determineCalleeSaves(MachineFunction &MF, BitVector &SavedRegs,
                            RegScavenger *RS) const override;

  /// Use the generic spill slots of the callee-saved registers.
  bool assignCalleeSavedSpillSlots(
      MachineFunction &MF, const TargetRegisterInfo *TRI,
      std::vector<CalleeSavedInfo> &CSI) const override {
    return false;
  }

  /// Store the callee-saved registers (st.q), marked as frame setup.
  bool spillCalleeSavedRegisters(MachineBasicBlock &MBB,
                                 MachineBasicBlock::iterator MI,
                                 ArrayRef<CalleeSavedInfo> CSI,
                                 const TargetRegisterInfo *TRI) const override;

  /// Load the callee-saved registers (ld.q), marked as frame destroy.
  bool
  restoreCalleeSavedRegisters(MachineBasicBlock &MBB,
                              MachineBasicBlock::iterator MI,
                              MutableArrayRef<CalleeSavedInfo> CSI,
                              const TargetRegisterInfo *TRI) const override;

  /// Return the offset of frame index FI from its frame register. The save
  /// slots of the callee-saved registers use r15: the prologue stores them
  /// and the epilogue loads them when r15 is the value after the prologue.
  StackOffset getFrameIndexReference(const MachineFunction &MF, int FI,
                                     Register &FrameReg) const override;

  /// Add an emergency spill slot for the register scavenger when a
  /// displacement can be too large for a load or a store.
  void processFunctionBeforeFrameFinalized(MachineFunction &MF,
                                           RegScavenger *RS) const override;

  /// Replace ADJCALLSTACKDOWN and ADJCALLSTACKUP.
  MachineBasicBlock::iterator
  eliminateCallFramePseudoInstr(MachineFunction &MF, MachineBasicBlock &MBB,
                                MachineBasicBlock::iterator I) const override;

private:
  /// Add Amount to r15. A large amount uses r1, which is not an argument
  /// or result register, when UseR1 is true; else it uses addi.l steps.
  void adjustStack(MachineBasicBlock &MBB, MachineBasicBlock::iterator MBBI,
                   const DebugLoc &DL, int64_t Amount, bool UseR1,
                   MachineInstr::MIFlag Flag) const;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_SUPERHFRAMELOWERING_H
