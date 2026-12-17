//===-- IA64TargetTransformInfo.cpp - IA-64 cost model --------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "IA64TargetTransformInfo.h"
#include "llvm/Analysis/LoopInfo.h"
#include "llvm/IR/InlineAsm.h"
#include "llvm/IR/IntrinsicInst.h"

using namespace llvm;

#define DEBUG_TYPE "ia64tti"

/// Select the innermost loops that can count in ar.lc.
bool IA64TTIImpl::isHardwareLoopProfitable(Loop *L, ScalarEvolution &SE,
                                           AssumptionCache &AC,
                                           TargetLibraryInfo *LibInfo,
                                           HardwareLoopInfo &HWLoopInfo) const {
  // ar.lc counts one loop at a time. Only an innermost loop uses it, so an
  // outer loop never has to save the count of an inner loop.
  if (!L->isInnermost())
    return false;

  for (BasicBlock *BB : L->blocks()) {
    for (Instruction &I : *BB) {
      if (auto *II = dyn_cast<IntrinsicInst>(&I)) {
        Intrinsic::ID ID = II->getIntrinsicID();
        if (ID == Intrinsic::set_loop_iterations ||
            ID == Intrinsic::start_loop_iterations ||
            ID == Intrinsic::loop_decrement ||
            ID == Intrinsic::loop_decrement_reg)
          return false;
        continue;
      }
      if (auto *CB = dyn_cast<CallBase>(&I)) {
        // Inline assembly can write ar.lc. A function that returns twice
        // (setjmp) can come back with the ar.lc of another time.
        if (CB->isInlineAsm() || CB->hasFnAttr(Attribute::ReturnsTwice))
          return false;
        // A call is permitted: ar.lc is preserved across calls.
      }
    }
  }

  LLVMContext &C = L->getHeader()->getContext();
  HWLoopInfo.CountType = Type::getInt64Ty(C);
  HWLoopInfo.LoopDecrement = ConstantInt::get(HWLoopInfo.CountType, 1);
  return true;
}
