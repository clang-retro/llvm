//===-- AlphaRegisterInfo.h - Alpha register information --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the Alpha register information of the code generator.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_ALPHA_ALPHAREGISTERINFO_H
#define LLVM_LIB_TARGET_ALPHA_ALPHAREGISTERINFO_H

#include "MCTargetDesc/AlphaMCTargetDesc.h"
#include "llvm/CodeGen/TargetRegisterInfo.h"

#define GET_REGINFO_HEADER
#include "AlphaGenRegisterInfo.inc"

namespace llvm {

/// The Alpha register information. The code generator uses these registers
/// for special tasks:
///   R15 (fp)  the frame pointer, when the function needs one;
///   R26 (ra)  the return address;
///   R27 (t12) the address of the callee of an indirect call;
///   R28 (at)  the scratch register for large frame offsets;
///   R29 (gp)  not used by Windows NT, kept free;
///   R30 (sp)  the stack pointer.
struct AlphaRegisterInfo : public AlphaGenRegisterInfo {
  /// Make the register information. R26 holds the return address.
  AlphaRegisterInfo();

  /// Return the registers that a function must keep.
  const MCPhysReg *getCalleeSavedRegs(const MachineFunction *MF) const override;

  /// Return the registers that a call keeps.
  const uint32_t *getCallPreservedMask(const MachineFunction &MF,
                                       CallingConv::ID CC) const override;

  /// Return the registers that the register allocator must not use.
  BitVector getReservedRegs(const MachineFunction &MF) const override;

  /// Replace a frame index operand with the frame register and an offset.
  bool eliminateFrameIndex(MachineBasicBlock::iterator MI, int SPAdj,
                           unsigned FIOperandNum,
                           RegScavenger *RS = nullptr) const override;

  /// Return the register that the frame offsets are relative to.
  Register getFrameRegister(const MachineFunction &MF) const override;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_ALPHA_ALPHAREGISTERINFO_H
