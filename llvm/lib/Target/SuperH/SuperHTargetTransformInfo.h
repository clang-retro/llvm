//===-- SuperHTargetTransformInfo.h - SuperH cost model ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the cost model that the IR passes use for SuperH.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_SUPERHTARGETTRANSFORMINFO_H
#define LLVM_LIB_TARGET_SUPERH_SUPERHTARGETTRANSFORMINFO_H

#include "SuperHSubtarget.h"
#include "SuperHTargetMachine.h"
#include "llvm/Analysis/TargetTransformInfo.h"
#include "llvm/CodeGen/BasicTTIImpl.h"

namespace llvm {

class SuperHTTIImpl final : public BasicTTIImplBase<SuperHTTIImpl> {
  using BaseT = BasicTTIImplBase<SuperHTTIImpl>;
  friend BaseT;

  const SuperHSubtarget *ST;
  const SuperHTargetLowering *TLI;

  /// Return the subtarget. BasicTTIImplBase needs it.
  const SuperHSubtarget *getST() const { return ST; }
  /// Return the target lowering. BasicTTIImplBase needs it.
  const SuperHTargetLowering *getTLI() const { return TLI; }

public:
  /// Make the cost model for function \p F.
  explicit SuperHTTIImpl(const SuperHTargetMachine *TM, const Function &F)
      : BaseT(TM, F.getDataLayout()), ST(TM->getSubtargetImpl(F)),
        TLI(ST->getTargetLowering()) {}

  /// The SH-4 operand cache uses lines of 32 bytes.
  unsigned getCacheLineSize() const override { return 32; }
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_SUPERHTARGETTRANSFORMINFO_H
