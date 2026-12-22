//===-- IA64LoopExitMerge.cpp - One block for small search loops ----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// A search loop such as strchr has two exits: one in the header (the
// character is found) and one in the latch (the end of the string):
//
//   header: c = load p; br (c == ch), found, latch
//   latch:  p2 = p + 1; br (c == 0), end, header
//
// The software pipeliner takes only loops of one block. If the latch has no
// effect other than its results, this pass moves the latch into the header
// and exits on the two conditions together:
//
//   header:   c = load p; p2 = p + 1
//             e1 = (c == ch); e2 = (c == 0)
//             br (e1 or e2), dispatch, header
//   dispatch: br (c == ch), found, end
//
// The first condition comes first, as before: when e1 is true, the loop goes
// to the first exit, whatever e2 is. The moved instructions lose their
// poison flags, because they now also run in the iteration where e1 is true.
//
// After loop rotation, the latch often loads the value that the header
// tests. Then the header can run early, but the latch cannot. The pass runs
// the header once before the loop, and moves the header into the latch.
//
// A loop that skips some characters exits in a switch, and its latch only
// goes back to the header:
//
//   header: c = load p; switch c, end [' ', latch; '\t', latch]
//   latch:  p2 = p + 1; br header
//
// The pass makes the switch a compare for each case and an "or", and moves
// the latch into the header.
//
//===----------------------------------------------------------------------===//

#include "IA64.h"
#include "llvm/Analysis/LoopInfo.h"
#include "llvm/Analysis/ValueTracking.h"
#include "llvm/IR/Dominators.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Instructions.h"
#include "llvm/InitializePasses.h"
#include "llvm/Pass.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Transforms/Utils/BasicBlockUtils.h"
#include "llvm/Transforms/Utils/SSAUpdater.h"
#include "llvm/Transforms/Utils/ValueMapper.h"

using namespace llvm;

#define DEBUG_TYPE "ia64-loop-exit-merge"

static cl::opt<bool>
    EnableExitMerge("ia64-loop-exit-merge", cl::Hidden, cl::init(true),
                    cl::desc("Merge the two exits of a small search loop, so "
                             "that the loop is one block"));

static cl::opt<unsigned>
    MaxLatchInstrs("ia64-loop-exit-merge-max", cl::Hidden, cl::init(8),
                   cl::desc("The most instructions in the latch of a loop "
                            "whose exits IA-64 merges"));

static cl::opt<unsigned>
    MaxSwitchCases("ia64-loop-exit-merge-max-cases", cl::Hidden, cl::init(4),
                   cl::desc("The most cases of a switch that IA-64 changes "
                            "to compares in a small loop"));

namespace {
/// The legacy pass that merges the exits of small search loops.
class IA64LoopExitMerge : public FunctionPass {
public:
  static char ID;

  /// Make the pass.
  IA64LoopExitMerge() : FunctionPass(ID) {}

  /// Return the name of the pass.
  StringRef getPassName() const override { return "IA64 loop exit merge"; }

  /// Ask for the loop information.
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.addRequired<LoopInfoWrapperPass>();
  }

  bool runOnFunction(Function &F) override;

private:
  bool mergeExits(Loop &L);
};
} // end anonymous namespace

char IA64LoopExitMerge::ID = 0;

INITIALIZE_PASS_BEGIN(IA64LoopExitMerge, DEBUG_TYPE, "IA64 loop exit merge",
                      false, false)
INITIALIZE_PASS_DEPENDENCY(LoopInfoWrapperPass)
INITIALIZE_PASS_END(IA64LoopExitMerge, DEBUG_TYPE, "IA64 loop exit merge",
                    false, false)

/// Make the pass that merges the exits of small search loops.
FunctionPass *llvm::createIA64LoopExitMergePass() {
  return new IA64LoopExitMerge();
}

/// Merge the exits of the innermost loops of \p F that have the shape of a
/// search loop. Return true if the function changed.
bool IA64LoopExitMerge::runOnFunction(Function &F) {
  if (!EnableExitMerge || skipFunction(F))
    return false;
  LoopInfo &LI = getAnalysis<LoopInfoWrapperPass>().getLoopInfo();
  SmallVector<Loop *, 8> Loops;
  for (Loop *L : LI.getLoopsInPreorder())
    if (L->isInnermost() && L->getNumBlocks() == 2)
      Loops.push_back(L);
  bool Changed = false;
  for (Loop *L : Loops)
    Changed |= mergeExits(*L);
  return Changed;
}

/// Return the condition that \p Br exits the loop on: its condition if its
/// first successor is \p Exit, else the inverse of it. A compare that only
/// \p Br reads gets the inverse predicate; else a "not" comes before \p Br.
static Value *exitCondition(CondBrInst &Br, BasicBlock *Exit) {
  Value *C = Br.getCondition();
  if (Br.getSuccessor(0) == Exit)
    return C;
  if (auto *Cmp = dyn_cast<CmpInst>(C); Cmp && Cmp->hasOneUse()) {
    Cmp->setPredicate(Cmp->getInversePredicate());
    Br.swapSuccessors();
    return Cmp;
  }
  IRBuilder<> B(&Br);
  return B.CreateNot(C, C->getName() + ".exit");
}

/// Return true if \p I is a load that can read from the address of \p Safe
/// instead: both are simple, in the same address space, and \p I reads no
/// more bytes.
static bool canUseSafeAddress(const Instruction &I, const LoadInst *Safe) {
  auto *LI = dyn_cast<LoadInst>(&I);
  if (!LI || !Safe || !LI->isSimple() ||
      LI->getPointerAddressSpace() != Safe->getPointerAddressSpace())
    return false;
  const DataLayout &DL = I.getDataLayout();
  return DL.getTypeStoreSize(LI->getType()).getFixedValue() <=
         DL.getTypeStoreSize(Safe->getType()).getFixedValue();
}

/// Return true if the non-PHI instructions of \p BB (but its terminator) have
/// no effect other than their results, and are not more than the limit. A
/// load can fault, but it is correct if it can read from the address of
/// \p Safe in the iterations that do not need it (see makeLoadsSafe).
static bool canSpeculate(BasicBlock &BB, const LoadInst *Safe = nullptr) {
  unsigned N = 0;
  for (Instruction &I : BB) {
    if (isa<PHINode>(I) || I.isTerminator())
      continue;
    if (++N > MaxLatchInstrs)
      return false;
    if (canUseSafeAddress(I, Safe))
      continue;
    if (!isSafeToSpeculativelyExecute(&I) || I.mayHaveSideEffects())
      return false;
  }
  return true;
}

/// Return the simple load of \p BB that reads the most bytes, or null.
/// The block runs in each iteration of the loop, so the address of this load
/// is valid in each iteration.
static LoadInst *findSafeLoad(BasicBlock &BB) {
  const DataLayout &DL = BB.getDataLayout();
  LoadInst *Best = nullptr;
  for (Instruction &I : BB)
    if (auto *LI = dyn_cast<LoadInst>(&I);
        LI && LI->isSimple() &&
        (!Best || DL.getTypeStoreSize(LI->getType()).getFixedValue() >
                      DL.getTypeStoreSize(Best->getType()).getFixedValue()))
      Best = LI;
  return Best;
}

/// Make the loads of \p Second, which now run after \p Safe in each
/// iteration, read from the address of \p Safe when \p E1 is true. Then they
/// cannot fault in the iteration that leaves through the first exit, where
/// their results are not used.
///
///   v = load p    becomes    q = select E1, safe, p; v = load q
static void makeLoadsSafe(ArrayRef<Instruction *> Moved, LoadInst *Safe,
                          Value *E1) {
  for (Instruction *I : Moved) {
    auto *LI = dyn_cast<LoadInst>(I);
    if (!LI || isSafeToSpeculativelyExecute(LI))
      continue;
    IRBuilder<> B(LI);
    Value *Q =
        B.CreateSelect(E1, Safe->getPointerOperand(), LI->getPointerOperand(),
                       LI->getPointerOperand()->getName() + ".safe");
    LI->setOperand(LI->getPointerOperandIndex(), Q);
    LI->setAlignment(std::min(LI->getAlign(), Safe->getAlign()));
    // The load can read other memory now: its type information is wrong.
    LI->dropUnknownNonDebugMetadata();
  }
}

/// Make \p First and \p Second one block. \p First is the loop header and
/// exits to \p Exit1; \p Second (its only successor in the loop) has no
/// PHI, can run before the condition of \p First is known, exits to
/// \p Exit2, and else goes back to \p First.
static void mergeBlocks(BasicBlock *First, BasicBlock *Second,
                        BasicBlock *Exit1, BasicBlock *Exit2,
                        LoadInst *Safe = nullptr) {
  auto *FBr = cast<CondBrInst>(First->getTerminator());
  auto *SBr = cast<CondBrInst>(Second->getTerminator());
  Value *E1 = exitCondition(*FBr, Exit1);
  // Move the second block into the first. The moved instructions also run
  // in the iteration that leaves through the first exit: drop their poison
  // flags.
  SmallVector<Instruction *, 8> Moved;
  for (Instruction &I : make_range(Second->begin(), SBr->getIterator())) {
    I.dropPoisonGeneratingAnnotations();
    Moved.push_back(&I);
  }
  First->splice(FBr->getIterator(), Second, Second->begin(),
                SBr->getIterator());
  if (Safe)
    makeLoadsSafe(Moved, Safe, E1);
  Value *E2 = exitCondition(*SBr, Exit2);
  if (auto *I = dyn_cast<Instruction>(E2); I && I->getParent() == Second)
    I->moveBefore(FBr->getIterator());

  // After the loop: the dispatch block goes to the first exit if E1 is
  // true, else to the second exit. The backend computes E1 again after a
  // pipelined loop (see IA64InstrInfo::rematerializeConditionUses).
  Function &F = *First->getParent();
  BasicBlock *Dispatch =
      BasicBlock::Create(F.getContext(), First->getName() + ".exit", &F, Exit1);
  // The loop falls through to the dispatch block. Then instruction
  // selection branches back to the loop on the inverse condition, as the
  // pipeliner needs.
  Dispatch->moveAfter(First);
  IRBuilder<> B(Dispatch);
  if (Exit1 == Exit2) {
    // One exit block: its PHI gets the value of the first exit if E1 is
    // true.
    for (PHINode &Phi : Exit1->phis()) {
      Value *V1 = Phi.getIncomingValueForBlock(First);
      Value *V2 = Phi.getIncomingValueForBlock(Second);
      Value *V = V1 == V2 ? V1 : B.CreateSelect(E1, V1, V2);
      Phi.removeIncomingValue(Second, /*DeletePHIIfEmpty=*/false);
      Phi.setIncomingBlock(Phi.getBasicBlockIndex(First), Dispatch);
      Phi.setIncomingValue(Phi.getBasicBlockIndex(Dispatch), V);
    }
    B.CreateBr(Exit1);
  } else {
    Exit1->replacePhiUsesWith(First, Dispatch);
    Exit2->replacePhiUsesWith(Second, Dispatch);
    B.CreateCondBr(E1, Exit1, Exit2);
  }

  // The loop exits on E1 or E2. E2 does not matter when E1 is true: the
  // freeze makes sure that it is not poison then.
  // Change the branch in place, so that the debug records before it stay.
  IRBuilder<> HB(FBr);
  Value *Any = HB.CreateOr(E1, HB.CreateFreeze(E2), "exit.any");
  FBr->setCondition(Any);
  FBr->setSuccessor(0, Dispatch);
  FBr->setSuccessor(1, First);
  First->replacePhiUsesWith(Second, First);
  // The debug records before the second branch have no block to go to.
  SBr->dropDbgRecords();
  SBr->eraseFromParent();
  Second->eraseFromParent();
}

/// Change the switch at the end of \p BB, a block of the loop \p L, to a
/// conditional branch if all of its cases go to one block, and only one of
/// this block and the default block is in \p L. The condition is an "or" of
/// a compare for each case. Return true if the block changed.
static bool switchToCompare(BasicBlock *BB, Loop &L) {
  auto *SI = dyn_cast<SwitchInst>(BB->getTerminator());
  if (!SI || SI->getNumCases() == 0 || SI->getNumCases() > MaxSwitchCases)
    return false;
  BasicBlock *Dest = SI->case_begin()->getCaseSuccessor();
  BasicBlock *Default = SI->getDefaultDest();
  if (Dest == Default || L.contains(Dest) == L.contains(Default) ||
      llvm::any_of(SI->cases(), [&](const SwitchInst::CaseHandle &C) {
        return C.getCaseSuccessor() != Dest;
      }))
    return false;
  IRBuilder<> B(SI);
  Value *Any = nullptr;
  for (const SwitchInst::CaseHandle &C : SI->cases()) {
    Value *Eq = B.CreateICmpEQ(SI->getCondition(), C.getCaseValue());
    Any = Any ? B.CreateOr(Any, Eq) : Eq;
  }
  // Each case is an edge to Dest: keep the PHI values of one of them.
  for (unsigned I = 1, E = SI->getNumCases(); I < E; ++I)
    Dest->removePredecessor(BB, /*KeepOneInputPHIs=*/true);
  B.CreateCondBr(Any, Dest, Default);
  SI->eraseFromParent();
  return true;
}

/// Move \p Latch, the latch of a loop that only goes back to the header
/// \p H, into \p H. \p Latch has no PHI and no effect other than its
/// results. Then the loop is one block, which exits at the branch of \p H.
static void mergeLatch(BasicBlock *H, BasicBlock *Latch) {
  Instruction *LBr = Latch->getTerminator();
  // The moved instructions also run in the iteration that exits.
  for (Instruction &I : make_range(Latch->begin(), LBr->getIterator()))
    I.dropPoisonGeneratingAnnotations();
  Instruction *HBr = H->getTerminator();
  H->splice(HBr->getIterator(), Latch, Latch->begin(), LBr->getIterator());
  HBr->replaceSuccessorWith(Latch, H);
  H->replacePhiUsesWith(Latch, H);
  LBr->dropDbgRecords();
  Latch->eraseFromParent();
}

/// Run the header \p H of a loop once before the loop, in a new block
/// after \p Preheader. Then the latch \p Latch is the header, and \p H
/// (with no PHI) is the latch. \p Exit is the exit of \p H.
static void peelHeader(BasicBlock *H, BasicBlock *Latch, BasicBlock *Preheader,
                       BasicBlock *Exit) {
  Function &F = *H->getParent();
  BasicBlock *Pre =
      BasicBlock::Create(F.getContext(), H->getName() + ".first", &F, Latch);
  ValueToValueMapTy VMap;
  for (PHINode &Phi : H->phis())
    VMap[&Phi] = Phi.getIncomingValueForBlock(Preheader);
  for (Instruction &I : *H) {
    if (isa<PHINode>(I))
      continue;
    Instruction *Copy = I.clone();
    if (I.hasName())
      Copy->setName(I.getName() + ".first");
    Copy->insertInto(Pre, Pre->end());
    VMap[&I] = Copy;
    RemapInstruction(Copy, VMap,
                     RF_IgnoreMissingLocals | RF_NoModuleLevelChanges);
  }
  Preheader->getTerminator()->replaceSuccessorWith(H, Pre);
  for (PHINode &Phi : Exit->phis()) {
    Value *V = Phi.getIncomingValueForBlock(H);
    if (Value *Copy = VMap.lookup(V))
      V = Copy;
    Phi.addIncoming(V, Pre);
  }

  // The values of H after H: from H, or from its copy when the loop starts.
  SmallVector<Use *, 8> Uses;
  for (Instruction &I : *H) {
    Uses.clear();
    for (Use &U : I.uses()) {
      auto *User = cast<Instruction>(U.getUser());
      BasicBlock *UseBB = User->getParent();
      if (auto *Phi = dyn_cast<PHINode>(User))
        UseBB = Phi->getIncomingBlock(U);
      if (UseBB != H && User->getParent() != Pre)
        Uses.push_back(&U);
    }
    if (Uses.empty())
      continue;
    SSAUpdater SSA;
    SSA.Initialize(I.getType(), I.getName());
    SSA.AddAvailableValue(H, &I);
    SSA.AddAvailableValue(Pre, VMap[&I]);
    for (Use *U : Uses)
      SSA.RewriteUse(*U);
  }
  for (PHINode &Phi : H->phis())
    Phi.removeIncomingValue(Preheader, /*DeletePHIIfEmpty=*/false);
  FoldSingleEntryPHINodes(H);
}

/// Merge the two exits of the loop \p L (a header and a latch that both
/// exit) if the latch, or else the header, can run before the condition of
/// the other block is known. Return true if the loop changed. The loop
/// information is not correct after a change.
bool IA64LoopExitMerge::mergeExits(Loop &L) {
  BasicBlock *H = L.getHeader();
  BasicBlock *Latch = L.getLoopLatch();
  BasicBlock *Preheader = L.getLoopPreheader();
  // A switch can have more than one edge to the latch.
  if (!Latch || !Preheader || Latch == H ||
      Latch->getUniquePredecessor() != H || !isa<PHINode>(H->front()))
    return false;
  bool Changed = switchToCompare(H, L);
  auto *HBr = dyn_cast<CondBrInst>(H->getTerminator());
  if (HBr && Latch->getSingleSuccessor() == H &&
      !isa<PHINode>(Latch->front()) && canSpeculate(*Latch)) {
    mergeLatch(H, Latch);
    LLVM_DEBUG(dbgs() << "IA64: merged the latch of a loop in "
                      << H->getParent()->getName() << "\n");
    return true;
  }
  auto *LBr = dyn_cast<CondBrInst>(Latch->getTerminator());
  if (!HBr || !LBr || isa<PHINode>(Latch->front()))
    return Changed;
  BasicBlock *Exit1 = HBr->getSuccessor(0) == Latch ? HBr->getSuccessor(1)
                                                    : HBr->getSuccessor(0);
  BasicBlock *Exit2 =
      LBr->getSuccessor(0) == H ? LBr->getSuccessor(1) : LBr->getSuccessor(0);
  if (L.contains(Exit1) || L.contains(Exit2) || Exit1->isEHPad() ||
      Exit2->isEHPad())
    return Changed;

  Function &F = *H->getParent();
  LoadInst *LatchLoad = findSafeLoad(*Latch);
  LoadInst *HeaderLoad = findSafeLoad(*H);
  if (canSpeculate(*Latch)) {
    mergeBlocks(H, Latch, Exit1, Exit2);
  } else if (canSpeculate(*H) || canSpeculate(*H, LatchLoad)) {
    // The latch loads the value that the header tests (a rotated loop).
    // Run the header once before the loop: then the latch comes first in
    // the iteration, and the header can run early. If the header also
    // loads (strcmp), its loads read a valid address of the latch when
    // they are not necessary. Their addresses then do not depend on a
    // value of the iteration before.
    LoadInst *Safe = canSpeculate(*H) ? nullptr : LatchLoad;
    peelHeader(H, Latch, Preheader, Exit1);
    mergeBlocks(Latch, H, Exit2, Exit1, Safe);
  } else if (canSpeculate(*Latch, HeaderLoad)) {
    mergeBlocks(H, Latch, Exit1, Exit2, HeaderLoad);
  } else {
    return Changed;
  }
  LLVM_DEBUG(dbgs() << "IA64: merged the exits of a loop in " << F.getName()
                    << "\n");
  return true;
}
