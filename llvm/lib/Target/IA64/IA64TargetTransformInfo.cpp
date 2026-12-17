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
#include "llvm/Support/CommandLine.h"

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

/// The loop and SLP vectorizers cannot make sure that a vector access is
/// aligned to 8 bytes. A misaligned ld8 or st8 is done one element at a time,
/// thus an automatic vector loop is almost always slower. Explicit vector code
/// (vector extensions) always uses the multimedia instructions.
static cl::opt<bool>
    EnableAutoVec("ia64-autovec", cl::Hidden, cl::init(false),
                  cl::desc("Let the vectorizers use 64-bit multimedia "
                           "vectors on IA-64"));

/// Return the width of a register of kind K. General registers have 64 bits.
/// Fixed vectors have 64 bits only when -ia64-autovec is set, and 0 bits
/// otherwise, so that the vectorizers do not make vectors.
TypeSize
IA64TTIImpl::getRegisterBitWidth(TargetTransformInfo::RegisterKind K) const {
  switch (K) {
  case TargetTransformInfo::RGK_Scalar:
    return TypeSize::getFixed(64);
  case TargetTransformInfo::RGK_FixedWidthVector:
    return TypeSize::getFixed(EnableAutoVec ? 64 : 0);
  case TargetTransformInfo::RGK_ScalableVector:
    break;
  }
  return TypeSize::getScalable(0);
}

InstructionCost IA64TTIImpl::getMemoryOpCost(
    unsigned Opcode, Type *Src, Align Alignment, unsigned AddressSpace,
    TargetTransformInfo::TargetCostKind CostKind,
    TargetTransformInfo::OperandValueInfo OpInfo, const Instruction *I) const {
  if (auto *VT = dyn_cast<FixedVectorType>(Src))
    if (Alignment < Align(8))
      // Each element: a load or a store, and a shift and an or or an extract.
      return 3 * VT->getNumElements();
  return BaseT::getMemoryOpCost(Opcode, Src, Alignment, AddressSpace, CostKind,
                                OpInfo, I);
}
