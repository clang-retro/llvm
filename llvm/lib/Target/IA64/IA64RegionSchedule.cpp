//===-- IA64RegionSchedule.cpp - Move work up into branch blocks ----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The machine scheduler works on one block at a time. A block that ends
// with a conditional branch often has free slots: a compare and a branch
// fill one group of six. Itanium compilers schedule along a path of blocks
// (a superblock) and move instructions of the next block up into these
// slots. This pass does that before register allocation, in SSA form.
//
// For each block B with two successors, the pass looks at each successor S
// that only B goes to, in the same loop as B, most probable first. It moves
// an instruction of S to the end of B (before the branch) if:
//   - the instruction is safe to execute on the other path: it does not
//     access memory, has no side effects and writes only virtual registers;
//   - it is not a copy;
//   - each register that it reads is ready in B: a value from B, from a
//     block before B, from an instruction that the pass moved already, or a
//     constant register such as r0;
//   - B has a free slot, and the instruction can start before B ends.
// The instruction then runs in parallel with the work of B and costs
// nothing on the other path. The scheduler and the bundler then see the
// larger block.
//
// Control speculation: an FP load of S that comes before all stores, calls
// and instructions with side effects of S starts in B as a speculative
// advanced load (ldfd.sa). The load stays in S as a check load (ldfd.c.clr).
// If the early load deferred a fault or a store changed the memory, the
// ALAT has no entry, and the check load loads again.
//
//===----------------------------------------------------------------------===//

#include "IA64.h"
#include "IA64InstrInfo.h"
#include "IA64Subtarget.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/CodeGen/MachineBranchProbabilityInfo.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineLoopInfo.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/TargetSchedule.h"
#include "llvm/InitializePasses.h"
#include "llvm/Support/CommandLine.h"

using namespace llvm;

#define DEBUG_TYPE "ia64-region-sched"

STATISTIC(NumMoved, "Number of instructions moved up into a branch block");
STATISTIC(NumSpeculated, "Number of FP loads moved up as ld.sa");

static cl::opt<bool> EnableRegionSched(
    "ia64-region-sched", cl::Hidden, cl::init(true),
    cl::desc("Move instructions of a successor up into the free slots of "
             "the block with the branch"));

static cl::opt<unsigned> MaxMovedPerEdge(
    "ia64-region-sched-max", cl::Hidden, cl::init(8),
    cl::desc("The most instructions to move up from one successor"));

static cl::opt<bool> EnableControlSpec(
    "ia64-control-spec", cl::Hidden, cl::init(true),
    cl::desc("Move FP loads of a successor up into the branch block as "
             "speculative advanced loads (ldfd.sa)"));

namespace {
/// The most loads that one block can start with ld.sa. The Itanium 2 ALAT
/// has 32 entries, and IA64DataSpeculation uses some of them.
constexpr unsigned MaxSpeculatedPerBlock = 8;

/// The issue width of Itanium 2: two bundles of three slots each cycle.
constexpr unsigned IssueWidth = 6;

class IA64RegionSchedule : public MachineFunctionPass {
public:
  static char ID;
  IA64RegionSchedule() : MachineFunctionPass(ID) {}

  /// Return the name of the pass.
  StringRef getPassName() const override { return "IA64 region scheduling"; }

  /// Declare the loop and branch probability analyses. The pass does not
  /// change the blocks or the loops.
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.addRequired<MachineLoopInfoWrapperPass>();
    AU.addRequired<MachineBranchProbabilityInfoWrapperPass>();
    AU.addPreserved<MachineLoopInfoWrapperPass>();
    AU.setPreservesCFG();
    MachineFunctionPass::getAnalysisUsage(AU);
  }

  /// Move instructions up into the branch blocks of \p MF. Return true if
  /// \p MF changed.
  bool runOnMachineFunction(MachineFunction &MF) override;

private:
  const TargetInstrInfo *TII = nullptr;
  MachineRegisterInfo *MRI = nullptr;
  TargetSchedModel SchedModel;

  /// The cycle at which each virtual register that block B writes is ready,
  /// counted from the start of B.
  DenseMap<Register, unsigned> Ready;
  /// The number of cycles and the number of instructions of B.
  unsigned Length = 0, Count = 0;

  /// Compute Ready, Length and Count for \p B.
  void measure(MachineBasicBlock &B);
  /// Return the first cycle at which \p MI can start in B, or ~0U if a
  /// register that it reads is not ready in B.
  unsigned earliestStart(const MachineInstr &MI, const MachineBasicBlock &S);
  /// True if \p MI can execute on a path that does not need it.
  bool isSafeToSpeculate(const MachineInstr &MI) const;
  /// Move instructions of \p S up into \p B. Return true if one moved.
  bool moveUp(MachineBasicBlock &B, MachineBasicBlock &S);
  /// Start the FP load \p MI of S in B with ld.sa, before \p InsertPt, and
  /// make \p MI its check load. Return true if it did.
  bool speculateLoad(MachineInstr &MI, MachineBasicBlock &B,
                     MachineBasicBlock::iterator InsertPt);
  /// The number of loads that the current block starts with ld.sa.
  unsigned Speculated = 0;
};
} // end anonymous namespace

char IA64RegionSchedule::ID = 0;

INITIALIZE_PASS_BEGIN(IA64RegionSchedule, DEBUG_TYPE, "IA64 region scheduling",
                      false, false)
INITIALIZE_PASS_DEPENDENCY(MachineLoopInfoWrapperPass)
INITIALIZE_PASS_DEPENDENCY(MachineBranchProbabilityInfoWrapperPass)
INITIALIZE_PASS_END(IA64RegionSchedule, DEBUG_TYPE, "IA64 region scheduling",
                    false, false)

/// Return a new region scheduling pass.
FunctionPass *llvm::createIA64RegionSchedulePass() {
  return new IA64RegionSchedule();
}

void IA64RegionSchedule::measure(MachineBasicBlock &B) {
  Ready.clear();
  Length = 1;
  Count = 0;
  for (MachineInstr &MI : B) {
    if (MI.isMetaInstruction())
      continue;
    ++Count;
    if (MI.isTerminator())
      continue;
    unsigned Start = 0;
    for (const MachineOperand &MO : MI.uses())
      if (MO.isReg() && MO.getReg().isVirtual()) {
        auto It = Ready.find(MO.getReg());
        if (It != Ready.end())
          Start = std::max(Start, It->second);
      }
    unsigned Lat = std::max(1u, SchedModel.computeInstrLatency(&MI));
    for (const MachineOperand &MO : MI.defs())
      if (MO.isReg() && MO.getReg().isVirtual())
        Ready[MO.getReg()] = Start + Lat;
    Length = std::max(Length, Start + 1);
  }
  // The resources of B: six instructions each cycle.
  Length = std::max(Length, (Count + IssueWidth - 1) / IssueWidth);
}

unsigned IA64RegionSchedule::earliestStart(const MachineInstr &MI,
                                           const MachineBasicBlock &S) {
  unsigned Start = 0;
  for (const MachineOperand &MO : MI.uses()) {
    if (!MO.isReg() || !MO.getReg())
      continue;
    Register R = MO.getReg();
    // Only a constant register (r0, f0, f1, p0) has the same value in B.
    if (R.isPhysical()) {
      if (!MRI->isConstantPhysReg(R))
        return ~0U;
      continue;
    }
    // A value of S that did not move is not ready in B.
    MachineInstr *Def = MRI->getVRegDef(R);
    auto It = Ready.find(R);
    if (It != Ready.end())
      Start = std::max(Start, It->second);
    else if (!Def || Def->getParent() == &S)
      return ~0U;
  }
  return Start;
}

bool IA64RegionSchedule::isSafeToSpeculate(const MachineInstr &MI) const {
  // A copy costs nothing after register coalescing: moving it only makes
  // a value live longer.
  if (MI.isPHI() || MI.isCopyLike() || MI.isTerminator() || MI.isCall() ||
      MI.isInlineAsm() || MI.mayLoadOrStore() || MI.hasUnmodeledSideEffects() ||
      MI.hasOrderedMemoryRef() || MI.isConvergent() || MI.isMetaInstruction())
    return false;
  for (const MachineOperand &MO : MI.operands()) {
    if (!MO.isReg() || !MO.getReg())
      continue;
    // Implicit operands are registers such as ar.lc and ar.ccv.
    if (MO.isImplicit())
      return false;
    if (MO.isDef() && !MO.getReg().isVirtual())
      return false;
  }
  return true;
}

bool IA64RegionSchedule::moveUp(MachineBasicBlock &B, MachineBasicBlock &S) {
  bool Changed = false;
  unsigned Moved = 0;
  bool LoadsMayMove = EnableControlSpec;
  MachineBasicBlock::iterator InsertPt = B.getFirstTerminator();
  for (MachineBasicBlock::iterator I = S.getFirstNonPHI(), E = S.end();
       I != E && Moved < MaxMovedPerEdge && Count < Length * IssueWidth;) {
    MachineInstr &MI = *I++;
    if (MI.isTerminator())
      break;
    // A load after a store, a call or an instruction with side effects in S
    // must stay after it.
    if (MI.mayStore() || MI.isCall() || MI.hasUnmodeledSideEffects() ||
        MI.isInlineAsm())
      LoadsMayMove = false;
    if (LoadsMayMove && speculateLoad(MI, B, InsertPt)) {
      ++Count;
      Changed = true;
      continue;
    }
    if (!isSafeToSpeculate(MI))
      continue;
    unsigned Start = earliestStart(MI, S);
    if (Start >= Length)
      continue;
    LLVM_DEBUG(dbgs() << "Move up into " << printMBBReference(B) << ": " << MI);
    B.splice(InsertPt, &S, MI.getIterator());
    unsigned Lat = std::max(1u, SchedModel.computeInstrLatency(&MI));
    for (const MachineOperand &MO : MI.defs())
      if (MO.isReg() && MO.getReg().isVirtual())
        Ready[MO.getReg()] = Start + Lat;
    ++Count;
    ++Moved;
    ++NumMoved;
    Changed = true;
  }
  return Changed;
}

bool IA64RegionSchedule::speculateLoad(MachineInstr &MI, MachineBasicBlock &B,
                                       MachineBasicBlock::iterator InsertPt) {
  const IA64SpecLoad *Ops = findSpecLoadByPlain(MI.getOpcode());
  // Only FP loads: their spill (stf.spill) and copies keep a deferred fault
  // (NaTVal). An integer spill (st8) of a NaT register faults.
  if (!Ops || !Ops->IsFP || Speculated >= MaxSpeculatedPerBlock ||
      !MI.hasOneMemOperand() || MI.hasOrderedMemoryRef() ||
      Count >= Length * IssueWidth)
    return false;
  Register Dst = MI.getOperand(0).getReg();
  if (!Dst.isVirtual() || earliestStart(MI, *MI.getParent()) >= Length)
    return false;
  LLVM_DEBUG(dbgs() << "Start in " << printMBBReference(B)
                    << " with ld.sa: " << MI);
  Register Spec = MRI->createVirtualRegister(MRI->getRegClass(Dst));
  BuildMI(B, InsertPt, MI.getDebugLoc(), TII->get(Ops->SpecAdvanced), Spec)
      .add(MI.getOperand(1))
      .cloneMemRefs(MI);
  // The check load keeps the value if the ALAT entry is there, else it
  // loads again. A deferred fault writes no ALAT entry.
  MI.setDesc(TII->get(Ops->Check));
  MI.insert(MI.operands_begin() + 1,
            MachineOperand::CreateReg(Spec, /*isDef=*/false));
  MRI->clearKillFlags(MI.getOperand(2).getReg());
  ++Speculated;
  ++NumSpeculated;
  return true;
}

bool IA64RegionSchedule::runOnMachineFunction(MachineFunction &MF) {
  if (!EnableRegionSched || skipFunction(MF.getFunction()))
    return false;
  const TargetSubtargetInfo &STI = MF.getSubtarget();
  TII = STI.getInstrInfo();
  MRI = &MF.getRegInfo();
  SchedModel.init(&STI);
  MachineLoopInfo &MLI = getAnalysis<MachineLoopInfoWrapperPass>().getLI();
  const MachineBranchProbabilityInfo &MBPI =
      getAnalysis<MachineBranchProbabilityInfoWrapperPass>().getMBPI();

  bool Changed = false;
  for (MachineBasicBlock &B : MF) {
    if (B.succ_size() != 2)
      continue;
    MachineBasicBlock *TBB = nullptr, *FBB = nullptr;
    SmallVector<MachineOperand, 4> Cond;
    if (TII->analyzeBranch(B, TBB, FBB, Cond) || Cond.empty())
      continue;
    // The successors that only B goes to, in the loop of B, most probable
    // first.
    SmallVector<MachineBasicBlock *, 2> Succs;
    for (MachineBasicBlock *S : B.successors())
      if (S != &B && S->pred_size() == 1 && !S->isEHPad() &&
          !S->hasAddressTaken() && MLI.getLoopFor(S) == MLI.getLoopFor(&B))
        Succs.push_back(S);
    if (Succs.empty())
      continue;
    if (Succs.size() == 2 && MBPI.getEdgeProbability(&B, Succs[1]) >
                                 MBPI.getEdgeProbability(&B, Succs[0]))
      std::swap(Succs[0], Succs[1]);
    measure(B);
    Speculated = 0;
    for (MachineBasicBlock *S : Succs)
      Changed |= moveUp(B, *S);
  }
  return Changed;
}
