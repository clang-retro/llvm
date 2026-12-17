//===-- AlphaMachineFunctionInfo.h - Alpha function information -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the Alpha information of a machine function.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_ALPHA_ALPHAMACHINEFUNCTIONINFO_H
#define LLVM_LIB_TARGET_ALPHA_ALPHAMACHINEFUNCTIONINFO_H

#include "llvm/CodeGen/MachineFunction.h"

namespace llvm {

/// The Alpha information of a machine function: the variable argument area
/// of a function with variable arguments.
class AlphaFunctionInfo : public MachineFunctionInfo {
  /// The frame index of the save area of the integer argument registers.
  int VarArgsFrameIndex = 0;
  /// The offset of the first unnamed argument from the save area.
  unsigned VarArgsOffset = 0;

public:
  /// Make the information of a function.
  AlphaFunctionInfo(const Function &F, const TargetSubtargetInfo *STI) {}

  /// Copy the information to the clone of a function.
  MachineFunctionInfo *
  clone(BumpPtrAllocator &Allocator, MachineFunction &DestMF,
        const DenseMap<MachineBasicBlock *, MachineBasicBlock *> &Src2DstMBB)
      const override;

  int getVarArgsFrameIndex() const { return VarArgsFrameIndex; }
  void setVarArgsFrameIndex(int I) { VarArgsFrameIndex = I; }
  unsigned getVarArgsOffset() const { return VarArgsOffset; }
  void setVarArgsOffset(unsigned O) { VarArgsOffset = O; }
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_ALPHA_ALPHAMACHINEFUNCTIONINFO_H
