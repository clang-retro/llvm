//===-- SuperHMachineFunctionInfo.h - SuperH function info ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SuperH information of a machine function.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_SUPERHMACHINEFUNCTIONINFO_H
#define LLVM_LIB_TARGET_SUPERH_SUPERHMACHINEFUNCTIONINFO_H

#include "llvm/CodeGen/MachineFunction.h"

namespace llvm {

/// The SuperH information of a function: the variable-argument save area
/// and the sizes that the frame lowering uses.
class SuperHFunctionInfo : public MachineFunctionInfo {
  /// The frame index of the save area of the variable-argument registers.
  int VarArgsSaveIndex = 0;
  /// The frame index of the first variable argument on the stack.
  int VarArgsStackIndex = 0;
  /// The number of general registers (r4-r7) that the named arguments use.
  unsigned NumNamedIntRegs = 0;
  /// The number of single-precision registers (fr4-fr11) that the named
  /// arguments use.
  unsigned NumNamedFPRegs = 0;
  /// The size of the callee-saved register area.
  unsigned CalleeSavedSize = 0;
  /// The size of the area just below the incoming stack pointer that holds
  /// the unnamed r4-r7 of a variable-argument function without an FPU. On
  /// the SH-5, the area holds the argument registers that the
  /// incoming-argument trampoline stores.
  unsigned VarArgsAreaSize = 0;
  /// The SH-5 cookie of the incoming-argument trampoline, or 0 if the
  /// prologue does not call the trampoline.
  uint32_t SH5IncomingCookie = 0;
  /// The virtual register that holds the address of the GOT, or 0.
  Register GlobalBaseReg;

public:
  /// Make the information of a function.
  SuperHFunctionInfo(const Function &F, const TargetSubtargetInfo *STI) {}

  /// Copy the information to another function (for the MIR printer).
  MachineFunctionInfo *
  clone(BumpPtrAllocator &Allocator, MachineFunction &DestMF,
        const DenseMap<MachineBasicBlock *, MachineBasicBlock *> &Src2DstMBB)
      const override;

  int getVarArgsSaveIndex() const { return VarArgsSaveIndex; }
  void setVarArgsSaveIndex(int I) { VarArgsSaveIndex = I; }
  int getVarArgsStackIndex() const { return VarArgsStackIndex; }
  void setVarArgsStackIndex(int I) { VarArgsStackIndex = I; }
  unsigned getNumNamedIntRegs() const { return NumNamedIntRegs; }
  void setNumNamedIntRegs(unsigned N) { NumNamedIntRegs = N; }
  unsigned getNumNamedFPRegs() const { return NumNamedFPRegs; }
  void setNumNamedFPRegs(unsigned N) { NumNamedFPRegs = N; }
  unsigned getCalleeSavedSize() const { return CalleeSavedSize; }
  void setCalleeSavedSize(unsigned S) { CalleeSavedSize = S; }
  unsigned getVarArgsAreaSize() const { return VarArgsAreaSize; }
  void setVarArgsAreaSize(unsigned S) { VarArgsAreaSize = S; }
  uint32_t getSH5IncomingCookie() const { return SH5IncomingCookie; }
  void setSH5IncomingCookie(uint32_t C) { SH5IncomingCookie = C; }
  Register getGlobalBaseReg() const { return GlobalBaseReg; }
  void setGlobalBaseReg(Register R) { GlobalBaseReg = R; }
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_SUPERHMACHINEFUNCTIONINFO_H
