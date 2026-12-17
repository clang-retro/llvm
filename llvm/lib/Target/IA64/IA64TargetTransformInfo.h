//===-- IA64TargetTransformInfo.h - IA-64 cost model ------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The IA-64 target transform information. It uses the basic cost model and
// tells the HardwareLoops pass which loops can use ar.lc and br.cloop.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_IA64_IA64TARGETTRANSFORMINFO_H
#define LLVM_LIB_TARGET_IA64_IA64TARGETTRANSFORMINFO_H

#include "IA64Subtarget.h"
#include "IA64TargetMachine.h"
#include "llvm/Analysis/TargetTransformInfo.h"
#include "llvm/CodeGen/BasicTTIImpl.h"

namespace llvm {

class IA64TTIImpl final : public BasicTTIImplBase<IA64TTIImpl> {
  using BaseT = BasicTTIImplBase<IA64TTIImpl>;
  friend BaseT;

  const IA64Subtarget *ST;
  const IA64TargetLowering *TLI;

  /// Return the subtarget. BasicTTIImplBase needs it.
  const IA64Subtarget *getST() const { return ST; }
  /// Return the target lowering. BasicTTIImplBase needs it.
  const IA64TargetLowering *getTLI() const { return TLI; }

public:
  /// Make the cost model for function \p F.
  explicit IA64TTIImpl(const IA64TargetMachine *TM, const Function &F)
      : BaseT(TM, F.getDataLayout()), ST(TM->getSubtargetImpl(F)),
        TLI(ST->getTargetLowering()) {}

  /// Return true if loop \p L can count its iterations in ar.lc and close
  /// with br.cloop. The loop must not have a hardware-loop intrinsic, inline
  /// assembly or a call to a function that returns twice.
  bool isHardwareLoopProfitable(Loop *L, ScalarEvolution &SE,
                                AssumptionCache &AC, TargetLibraryInfo *LibInfo,
                                HardwareLoopInfo &HWLoopInfo) const override;

  /// IA-64 addresses memory only through a register, and its loads and
  /// stores can add an increment to it after the access. Ask loop strength
  /// reduction for addresses that post-increment loads and stores can use.
  TargetTransformInfo::AddressingModeKind
  getPreferredAddressingMode(const Loop *L,
                             ScalarEvolution *SE) const override {
    return TargetTransformInfo::AMK_PostIndexed;
  }

  /// The Itanium 2 L2 and L3 caches use lines of 128 bytes. The loop data
  /// prefetch pass uses this size to make one lfetch for each line.
  unsigned getCacheLineSize() const override { return 128; }

  /// The loop data prefetch pass prefetches the data that the loop uses
  /// approximately this number of instructions later. A miss to memory
  /// costs approximately 200 cycles, and a bundle has three instructions.
  unsigned getPrefetchDistance() const override { return 600; }

  /// lfetch.excl gets a line for a write, so prefetch stores too.
  bool enableWritePrefetching() const override { return true; }

  /// The general registers hold scalars and the 64-bit vectors of the
  /// multimedia instructions (class 1). About 96 are free for values.
  unsigned getNumberOfRegisters(unsigned ClassID) const override {
    return ClassID == 1 ? 64 : 96;
  }

  /// Scalars have 64 bits. Fixed vectors (v8i8, v4i16, v2i32) have 64 bits
  /// only with -ia64-autovec. There are no scalable vectors.
  TypeSize
  getRegisterBitWidth(TargetTransformInfo::RegisterKind K) const override;

  /// The cost of a load or a store. ld8 and st8 of a 64-bit vector must be
  /// aligned to 8 bytes; a vector access with less alignment is done one
  /// element at a time.
  InstructionCost getMemoryOpCost(
      unsigned Opcode, Type *Src, Align Alignment, unsigned AddressSpace,
      TargetTransformInfo::TargetCostKind CostKind,
      TargetTransformInfo::OperandValueInfo OpInfo =
          {TargetTransformInfo::OK_AnyValue, TargetTransformInfo::OP_None},
      const Instruction *I = nullptr) const override;
};

} // end namespace llvm

#endif // LLVM_LIB_TARGET_IA64_IA64TARGETTRANSFORMINFO_H
