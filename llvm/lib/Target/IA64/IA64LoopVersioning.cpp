//===-- IA64LoopVersioning.cpp - Alias checks for software pipelining -----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The software pipeliner cannot start the load of the next iteration before
// the store of this iteration if the two can write and read the same memory.
// A loop such as "a[i] = b[i] * 2.0" with pointers that can overlap then
// takes the full latency of each iteration (load, operation, store).
//
// This pass makes two versions of such a loop. A run-time check of the
// address ranges selects the version. The version for ranges that do not
// overlap has noalias metadata, so the pipeliner can overlap its
// iterations. The other version is the original loop.
//
// The pass selects only small innermost loops with a known iteration count
// and at most four pointer checks, because a larger loop is not pipelined
// and only gets bigger.
//
//===----------------------------------------------------------------------===//

#include "IA64.h"
#include "llvm/Analysis/AssumptionCache.h"
#include "llvm/Analysis/LoopAccessAnalysis.h"
#include "llvm/Analysis/LoopInfo.h"
#include "llvm/Analysis/ScalarEvolution.h"
#include "llvm/IR/Dominators.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Transforms/Utils/LoopSimplify.h"
#include "llvm/Transforms/Utils/LoopUtils.h"
#include "llvm/Transforms/Utils/LoopVersioning.h"

using namespace llvm;

#define DEBUG_TYPE "ia64-loop-versioning"

static cl::opt<unsigned> MaxChecks(
    "ia64-loop-versioning-max-checks", cl::Hidden, cl::init(4),
    cl::desc("The most pointer checks for a loop that IA-64 versions"));

static cl::opt<unsigned>
    MaxInstrs("ia64-loop-versioning-max-instrs", cl::Hidden, cl::init(64),
              cl::desc("The most instructions in a loop that IA-64 versions"));

/// Return true if \p L has at most MaxInstrs instructions.
static bool isSmall(const Loop &L) {
  unsigned Instrs = 0;
  for (BasicBlock *BB : L.blocks())
    Instrs += BB->size();
  return Instrs <= MaxInstrs;
}

/// Return true if \p L is a small innermost loop with one exit, a known
/// iteration count, and pointer checks that make its memory accesses
/// independent.
static bool isCandidate(Loop &L, const LoopAccessInfo &LAI,
                        ScalarEvolution &SE) {
  if (!L.isInnermost() || !L.isLoopSimplifyForm() || !L.isRotatedForm() ||
      !L.getExitingBlock() || LAI.hasConvergentOp())
    return false;
  unsigned Checks = LAI.getNumRuntimePointerChecks();
  if (!Checks || Checks > MaxChecks ||
      !LAI.getPSE().getPredicate().isAlwaysTrue())
    return false;
  if (isa<SCEVCouldNotCompute>(SE.getBackedgeTakenCount(&L)))
    return false;
  return isSmall(L);
}

/// Version each candidate innermost loop of \p F with a run-time alias
/// check. Put noalias metadata on the version for ranges that do not overlap.
PreservedAnalyses IA64LoopVersioningPass::run(Function &F,
                                              FunctionAnalysisManager &AM) {
  // Two versions of a loop make the code larger.
  if (F.hasOptSize())
    return PreservedAnalyses::all();
  auto &SE = AM.getResult<ScalarEvolutionAnalysis>(F);
  auto &LI = AM.getResult<LoopAnalysis>(F);
  auto &LAIs = AM.getResult<LoopAccessAnalysis>(F);
  auto &DT = AM.getResult<DominatorTreeAnalysis>(F);
  auto &AC = AM.getResult<AssumptionAnalysis>(F);

  // Versioning makes new loops: collect the loops first.
  SmallVector<Loop *, 8> Worklist;
  for (Loop *L : LI.getLoopsInPreorder())
    if (L->isInnermost())
      Worklist.push_back(L);

  bool Changed = false;
  for (Loop *L : Worklist) {
    // Earlier passes can leave a loop without dedicated exit blocks.
    // LoopVersioning needs the simplified form.
    if (!L->isLoopSimplifyForm() && L->isRotatedForm() && isSmall(*L)) {
      Changed |= simplifyLoop(L, &DT, &LI, &SE, &AC, nullptr,
                              /*PreserveLCSSA=*/false);
      LAIs.clear();
    }
    const LoopAccessInfo &LAI = LAIs.getInfo(*L);
    if (!isCandidate(*L, LAI, SE))
      continue;
    if (!L->isRecursivelyLCSSAForm(DT, LI))
      formLCSSARecursively(*L, DT, &LI, &SE);
    LoopVersioning LVer(LAI, LAI.getRuntimePointerChecking()->getChecks(), L,
                        &LI, &DT, &SE);
    LVer.versionLoop();
    LVer.annotateLoopWithNoAlias();
    LAIs.clear();
    Changed = true;
  }
  if (!Changed)
    return PreservedAnalyses::all();
  PreservedAnalyses PA;
  PA.preserve<DominatorTreeAnalysis>();
  PA.preserve<LoopAnalysis>();
  return PA;
}
