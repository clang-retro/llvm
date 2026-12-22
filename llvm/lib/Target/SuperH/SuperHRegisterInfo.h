//===-- SuperHRegisterInfo.h - SuperH register information ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SuperH register information.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_SUPERHREGISTERINFO_H
#define LLVM_LIB_TARGET_SUPERH_SUPERHREGISTERINFO_H

#include "MCTargetDesc/SuperHMCTargetDesc.h"
#include "llvm/CodeGen/TargetRegisterInfo.h"

#define GET_REGINFO_HEADER
#include "SuperHGenRegisterInfo.inc"

namespace llvm {

class SuperHSubtarget;

struct SuperHRegisterInfo : public SuperHGenRegisterInfo {
  /// Make the register information. PR holds the return address.
  SuperHRegisterInfo();

  /// Return the callee-saved registers of a function.
  const MCPhysReg *getCalleeSavedRegs(const MachineFunction *MF) const override;

  /// Return the registers that a call keeps.
  const uint32_t *getCallPreservedMask(const MachineFunction &MF,
                                       CallingConv::ID CC) const override;
  /// Return the registers that an SH-5 call through the SHcompact call
  /// trampoline with a 64-bit result keeps.
  const uint32_t *getSH5RetTrampPreservedMask(const MachineFunction &MF) const;

  /// Return the registers that the register allocator must not use.
  BitVector getReservedRegs(const MachineFunction &MF) const override;

  /// Frame index elimination can need a free register.
  bool requiresRegisterScavenging(const MachineFunction &MF) const override {
    return true;
  }
  bool requiresFrameIndexScavenging(const MachineFunction &MF) const override {
    return true;
  }
  /// Refuse to join a copy when the joined register would have a class
  /// of one register (r0 or fr0). The instructions that need r0 or fr0
  /// get a copy from the selector; a long range in r0 or fr0 makes the
  /// allocation fail.
  bool shouldCoalesce(MachineInstr *MI, const TargetRegisterClass *SrcRC,
                      unsigned SubReg, const TargetRegisterClass *DstRC,
                      unsigned DstSubReg, const TargetRegisterClass *NewRC,
                      LiveIntervals &LIS) const override {
    return NewRC->getNumRegs() > 1;
  }

  bool trackLivenessAfterRegAlloc(const MachineFunction &MF) const override {
    return true;
  }

  /// Replace the frame index operand of an instruction with the stack
  /// pointer or the frame pointer and an offset.
  bool eliminateFrameIndex(MachineBasicBlock::iterator MI, int SPAdj,
                           unsigned FIOperandNum,
                           RegScavenger *RS = nullptr) const override;

  /// Save a register for the register scavenger in MACH, when MACH is
  /// free. The emergency spill slot can be out of reach of mov.l
  /// @(disp,r15), for example above a large outgoing argument area.
  bool saveScavengerRegister(MachineBasicBlock &MBB,
                             MachineBasicBlock::iterator I,
                             MachineBasicBlock::iterator &UseMI,
                             const TargetRegisterClass *RC,
                             Register Reg) const override;

  /// Return r14 if the function has a frame pointer, else r15.
  Register getFrameRegister(const MachineFunction &MF) const override;

private:
  /// Replace the frame index operand of an SHmedia instruction.
  bool eliminateSMFrameIndex(MachineInstr &MI, unsigned FIOperandNum,
                             Register FrameReg, int64_t Offset) const;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_SUPERHREGISTERINFO_H
