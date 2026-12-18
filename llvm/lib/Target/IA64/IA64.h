//===-- IA64.h - Top-level interface for IA64 representation ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file contains the entry points for global functions defined in the LLVM
// IA64 back-end.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_IA64_IA64_H
#define LLVM_LIB_TARGET_IA64_IA64_H

#include "llvm/IR/PassManager.h"

namespace llvm {

class FunctionPass;
class PassRegistry;
class TargetMachine;

FunctionPass *createIA64ISelDag(TargetMachine &TM);
FunctionPass *createIA64BundlingPass();
FunctionPass *createIA64BundleOrderPass();
FunctionPass *createIA64SaveLoopCountPass();
FunctionPass *createIA64DataSpeculationPass();
FunctionPass *createIA64CheckLoadFixupPass();
FunctionPass *createIA64IntControlSpecPass();
FunctionPass *createIA64BranchHintsPass();
FunctionPass *createIA64SplitStoreAddressPass();
FunctionPass *createIA64RegionSchedulePass();
FunctionPass *createIA64LoopExitMergePass();
void initializeIA64DAGToDAGISelLegacyPass(PassRegistry &);
void initializeIA64DataSpeculationPass(PassRegistry &);
void initializeIA64CheckLoadFixupPass(PassRegistry &);
void initializeIA64IntControlSpecPass(PassRegistry &);
void initializeIA64BranchHintsPass(PassRegistry &);
void initializeIA64RegionSchedulePass(PassRegistry &);
void initializeIA64LoopExitMergePass(PassRegistry &);

/// Make two versions of a small innermost loop whose memory accesses can
/// overlap: a run-time check selects the version without overlap, which the
/// software pipeliner can pipeline (see IA64LoopVersioning.cpp).
class IA64LoopVersioningPass
    : public OptionalPassInfoMixin<IA64LoopVersioningPass> {
public:
  /// Version the candidate loops of \p F.
  PreservedAnalyses run(Function &F, FunctionAnalysisManager &AM);
};

} // end namespace llvm

#endif // LLVM_LIB_TARGET_IA64_IA64_H
