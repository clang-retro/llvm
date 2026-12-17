//===-- IA64Speculate.cpp - Data speculation of loads ---------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The scheduler cannot move a load above a store that can write the same
// memory. On IA-64 an advanced load (ld.a) can go above such a store. The
// processor keeps the address in the ALAT, and a store to that address
// removes the entry. A check load (ld.c.clr) stays where the load was. If the
// entry is still there, the check keeps the register value at no cost (Itanium
// 2 manual, table 4-1); else it loads again (8 cycles).
//
// IA64DataSpeculation runs before register allocation, on SSA. In each block
// it finds the loads that come after a store that can alias them, and that
// cannot alias them for certain. It puts an advanced load before the first of
// these stores and changes the load to a check load. The check load has the
// advanced load value as a tied input, so the two get the same register.
//
// IA64IntControlSpec runs after register allocation, before the second
// scheduler. It moves integer loads at the top of the likely successor of a
// conditional branch up into the block with the branch, as ld.sa, and makes
// the load a check load (ld.c.clr). A deferred fault of ld.sa writes NaT to
// the register and makes no ALAT entry, so the check loads again and the
// fault occurs only on the path that needs the value. The pass runs after
// register allocation because an integer spill (st8) of a NaT register
// causes a fault. The register must be dead on the other path.
//
// IA64CheckLoadFixup runs after register allocation. A check load is correct
// only if the last write of its register is the advanced load. If the
// register allocator put a copy or a reload between them, the pass makes the
// check load a plain load.
//
//===----------------------------------------------------------------------===//

#include "IA64.h"
#include "IA64InstrInfo.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/Analysis/AliasAnalysis.h"
#include "llvm/CodeGen/MachineBranchProbabilityInfo.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/TargetRegisterInfo.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"
#include "llvm/InitializePasses.h"
#include "llvm/Support/CommandLine.h"

using namespace llvm;

#define DEBUG_TYPE "ia64-speculate"

STATISTIC(NumAdvanced, "Number of loads moved above stores with ld.a");
STATISTIC(NumDemoted, "Number of check loads made plain loads again");
STATISTIC(NumIntSpec, "Number of integer loads moved above branches");

/// Off by default. An integer load that hits the first-level cache takes one
/// cycle on Itanium 2, and the use of ld.c.clr must be in a later
/// instruction group, so the move gives no cycles on a cache hit and costs
/// an M slot. It can help when the load misses the cache. Measure on
/// hardware before you turn it on.
static cl::opt<bool>
    IntControlSpec("ia64-int-control-spec", cl::Hidden, cl::init(false),
                   cl::desc("Move integer loads above branches as ld.sa "
                            "after register allocation"));

/// The most integer loads that move into one block.
static constexpr unsigned MaxIntSpecPerBlock = 4;

namespace {
/// Which loads the pass can move above stores.
enum class SpecKind { None, FP, All };
} // end anonymous namespace

static cl::opt<SpecKind> DataSpec(
    "ia64-data-spec", cl::Hidden, cl::init(SpecKind::FP),
    cl::desc("Loads that IA-64 data speculation moves above stores"),
    cl::values(clEnumValN(SpecKind::None, "none", "No data speculation"),
               clEnumValN(SpecKind::FP, "fp", "FP loads only (6 cycles)"),
               clEnumValN(SpecKind::All, "all", "FP and integer loads")));

/// The most advanced loads that can wait for their check in one block. The
/// Itanium 2 ALAT has 32 entries.
static constexpr unsigned MaxInFlight = 16;

namespace {
/// Move loads above the stores that can alias them, with ld.a and ld.c.
class IA64DataSpeculation : public MachineFunctionPass {
public:
  static char ID;
  IA64DataSpeculation() : MachineFunctionPass(ID) {
    initializeIA64DataSpeculationPass(*PassRegistry::getPassRegistry());
  }

  /// Return the name of the pass.
  StringRef getPassName() const override { return "IA64 data speculation"; }

  /// Ask for alias analysis, and keep the CFG.
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.addRequired<AAResultsWrapperPass>();
    AU.setPreservesCFG();
    MachineFunctionPass::getAnalysisUsage(AU);
  }

  /// Speculate the loads of each block of \p MF. Return true on a change.
  bool runOnMachineFunction(MachineFunction &MF) override;

private:
  /// Speculate the loads of \p MBB. Return true on a change.
  bool runOnBlock(MachineBasicBlock &MBB);

  /// Move \p Def, and the instructions that compute its inputs, above
  /// \p Before if they have no side effects and their inputs are ready there.
  /// \p Pos gives the position of each instruction in the block. Return true
  /// if \p Def is above \p Before after the call.
  bool hoistAddress(MachineInstr &Def, MachineInstr &Before,
                    DenseMap<const MachineInstr *, unsigned> &Pos,
                    unsigned Depth);

  /// Return true if \p Store writes the memory of \p Load for certain.
  bool mustAlias(const MachineInstr &Store, const MachineInstr &Load) const;

  AAResults *AA = nullptr;
  const TargetInstrInfo *TII = nullptr;
  MachineRegisterInfo *MRI = nullptr;
};

/// Make check loads plain loads where the register allocator broke the
/// connection to their advanced load.
class IA64CheckLoadFixup : public MachineFunctionPass {
public:
  static char ID;
  IA64CheckLoadFixup() : MachineFunctionPass(ID) {
    initializeIA64CheckLoadFixupPass(*PassRegistry::getPassRegistry());
  }

  /// Return the name of the pass.
  StringRef getPassName() const override { return "IA64 check load fixup"; }

  /// Keep the CFG.
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.setPreservesCFG();
    MachineFunctionPass::getAnalysisUsage(AU);
  }

  /// Examine each check load of \p MF. Return true on a change.
  bool runOnMachineFunction(MachineFunction &MF) override;

private:
  const TargetRegisterInfo *TRI = nullptr;

  bool isCheckedBy(const MachineInstr &Check, const IA64SpecLoad &Ops,
                   Register Dst, Register Addr) const;
};
} // end anonymous namespace

/// Move integer loads above conditional branches as ld.sa, after register
/// allocation.
class IA64IntControlSpec : public MachineFunctionPass {
public:
  static char ID;
  IA64IntControlSpec() : MachineFunctionPass(ID) {
    initializeIA64IntControlSpecPass(*PassRegistry::getPassRegistry());
  }

  /// Return the name of the pass.
  StringRef getPassName() const override {
    return "IA64 integer control speculation";
  }

  /// Ask for the branch probabilities, and keep the CFG.
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.addRequired<MachineBranchProbabilityInfoWrapperPass>();
    AU.setPreservesCFG();
    MachineFunctionPass::getAnalysisUsage(AU);
  }

  /// Speculate the loads of each conditional branch of \p MF. Return true
  /// on a change.
  bool runOnMachineFunction(MachineFunction &MF) override;

private:
  /// Move the loads at the top of \p Succ into \p MBB, above its
  /// terminators. \p Other is the other successor of \p MBB. Return true on a
  /// change.
  bool speculateInto(MachineBasicBlock &MBB, MachineBasicBlock &Succ,
                     MachineBasicBlock &Other);

  /// Make the reads of \p Dst from \p From to the next write of \p Dst in
  /// \p MBB read \p Spec. Return false, with no change, if \p Spec changes
  /// before, an operand cannot hold \p Spec, or \p Dst is live out of
  /// \p MBB.
  bool renameUses(MachineBasicBlock &MBB, MachineBasicBlock::iterator From,
                  Register Dst, Register Spec);

  const TargetInstrInfo *TII = nullptr;
  const TargetRegisterInfo *TRI = nullptr;
  const MachineRegisterInfo *MRI = nullptr;
};

char IA64DataSpeculation::ID = 0;
char IA64CheckLoadFixup::ID = 0;
char IA64IntControlSpec::ID = 0;

INITIALIZE_PASS_BEGIN(IA64DataSpeculation, "ia64-data-spec",
                      "IA64 data speculation", false, false)
INITIALIZE_PASS_DEPENDENCY(AAResultsWrapperPass)
INITIALIZE_PASS_END(IA64DataSpeculation, "ia64-data-spec",
                    "IA64 data speculation", false, false)
INITIALIZE_PASS(IA64CheckLoadFixup, "ia64-check-load-fixup",
                "IA64 check load fixup", false, false)
INITIALIZE_PASS_BEGIN(IA64IntControlSpec, "ia64-int-control-spec",
                      "IA64 integer control speculation", false, false)
INITIALIZE_PASS_DEPENDENCY(MachineBranchProbabilityInfoWrapperPass)
INITIALIZE_PASS_END(IA64IntControlSpec, "ia64-int-control-spec",
                    "IA64 integer control speculation", false, false)

/// Return true if \p MI stops all speculation: a call, an ordered memory
/// access, a fence, inline assembly or an instruction with side effects.
static bool isBarrier(const MachineInstr &MI) {
  return MI.isCall() || MI.isInlineAsm() || MI.hasUnmodeledSideEffects() ||
         MI.hasOrderedMemoryRef() || MI.isTerminator();
}

/// Return true if \p Store writes the memory of \p Load for certain: the same
/// address register, or the same IR value and offset.
bool IA64DataSpeculation::mustAlias(const MachineInstr &Store,
                                    const MachineInstr &Load) const {
  // The address is operand 0 of a store, and operand 1 of a post-increment
  // store (after the new address); operand 1 of a load.
  unsigned StoreAddr = Store.getNumExplicitDefs();
  if (Store.getOperand(StoreAddr).isReg() &&
      Store.getOperand(StoreAddr).getReg() == Load.getOperand(1).getReg())
    return true;
  if (!Store.hasOneMemOperand() || !Load.hasOneMemOperand())
    return false;
  const MachineMemOperand *SM = *Store.memoperands_begin();
  const MachineMemOperand *LM = *Load.memoperands_begin();
  if (SM->getValue() && SM->getValue() == LM->getValue() &&
      SM->getOffset() == LM->getOffset())
    return true;
  if (!SM->getValue() || !LM->getValue() || !AA)
    return false;
  MemoryLocation SL(SM->getValue(), SM->getSize(), SM->getAAInfo());
  MemoryLocation LL(LM->getValue(), LM->getSize(), LM->getAAInfo());
  return SM->getOffset() == LM->getOffset() &&
         AA->alias(SL, LL) == AliasResult::MustAlias;
}

/// Move \p Def above \p Before. The instructions are in SSA form, so a pure
/// instruction can move up to any place where its inputs are defined.
bool IA64DataSpeculation::hoistAddress(
    MachineInstr &Def, MachineInstr &Before,
    DenseMap<const MachineInstr *, unsigned> &Pos, unsigned Depth) {
  MachineBasicBlock &MBB = *Before.getParent();
  if (Def.getParent() != &MBB || Pos.lookup(&Def) < Pos.lookup(&Before))
    return true;
  if (Depth > 3 || Def.isPHI() || Def.mayLoadOrStore() || Def.isCall() ||
      Def.hasUnmodeledSideEffects() || Def.isInlineAsm() ||
      Def.getNumExplicitDefs() != 1 || Def.hasImplicitDef())
    return false;
  for (const MachineOperand &MO : Def.operands()) {
    if (!MO.isReg() || MO.isDef())
      continue;
    // A physical input (r0, gp) is only safe if it is constant.
    if (MO.getReg().isPhysical()) {
      if (!MRI->isConstantPhysReg(MO.getReg()))
        return false;
      continue;
    }
    MachineInstr *In = MRI->getVRegDef(MO.getReg());
    if (!In || !hoistAddress(*In, Before, Pos, Depth + 1))
      return false;
  }
  Def.moveBefore(&Before);
  // Positions are even; a moved instruction gets the odd one before Before.
  Pos[&Def] = Pos.lookup(&Before) - 1;
  return true;
}

/// Speculate the loads of \p MBB. The window is the part of the block after
/// the last barrier. For each load, find the first store in the window that
/// can alias it, with no store that must alias it after that store. Put an
/// advanced load before that store, after the address is defined.
bool IA64DataSpeculation::runOnBlock(MachineBasicBlock &MBB) {
  bool Changed = false;
  // The stores of the window, in block order, and the position of each
  // instruction in the block.
  SmallVector<MachineInstr *, 16> Stores;
  DenseMap<const MachineInstr *, unsigned> Pos;
  unsigned InFlight = 0;
  for (MachineInstr &MI : llvm::make_early_inc_range(MBB)) {
    // Even positions leave room for the instructions that hoistAddress moves.
    Pos[&MI] = 2 * (Pos.size() + 1);
    if (isBarrier(MI)) {
      Stores.clear();
      InFlight = 0;
      continue;
    }
    if (MI.mayStore()) {
      Stores.push_back(&MI);
      continue;
    }
    if (Stores.empty() || InFlight >= MaxInFlight)
      continue;
    const IA64SpecLoad *Ops = findSpecLoadByPlain(MI.getOpcode());
    if (!Ops || (!Ops->IsFP && DataSpec != SpecKind::All) ||
        !MI.hasOneMemOperand())
      continue;
    Register Addr = MI.getOperand(1).getReg();
    if (!Addr.isVirtual())
      continue;
    // The address must be defined before the advanced load. In SSA its one
    // definition is outside the block or before the load.
    MachineInstr *AddrDef = MRI->getVRegDef(Addr);
    if (!AddrDef)
      continue;
    unsigned DefPos = AddrDef->getParent() == &MBB ? Pos.lookup(AddrDef) : 0;
    // The first store that can alias the load, with no store that must alias
    // it after that store. The address can be computed after that store: then
    // hoistAddress moves the computation up.
    MachineInstr *First = nullptr;
    for (MachineInstr *St : llvm::reverse(Stores)) {
      if (mustAlias(*St, MI))
        break;
      if (!St->mayAlias(AA, MI, /*UseTBAA=*/true))
        continue;
      First = St;
    }
    if (!First)
      continue;
    if (AddrDef->getParent() == &MBB && DefPos > Pos.lookup(First) &&
        !hoistAddress(*AddrDef, *First, Pos, /*Depth=*/0))
      continue;

    const TargetRegisterClass *RC = MRI->getRegClass(MI.getOperand(0).getReg());
    Register Early = MRI->createVirtualRegister(RC);
    BuildMI(MBB, First->getIterator(), MI.getDebugLoc(),
            TII->get(Ops->Advanced), Early)
        .addReg(Addr)
        .addMemOperand(*MI.memoperands_begin());
    MRI->clearKillFlags(Addr);
    MI.setDesc(TII->get(Ops->Check));
    MI.insert(MI.operands_begin() + 1,
              MachineOperand::CreateReg(Early, /*isDef=*/false));
    ++NumAdvanced;
    ++InFlight;
    Changed = true;
    LLVM_DEBUG(dbgs() << "Advanced above " << *First << "  " << MI);
  }
  return Changed;
}

/// Speculate the loads of each block of \p MF.
bool IA64DataSpeculation::runOnMachineFunction(MachineFunction &MF) {
  if (DataSpec == SpecKind::None || skipFunction(MF.getFunction()))
    return false;
  AA = &getAnalysis<AAResultsWrapperPass>().getAAResults();
  TII = MF.getSubtarget().getInstrInfo();
  MRI = &MF.getRegInfo();
  bool Changed = false;
  for (MachineBasicBlock &MBB : MF)
    Changed |= runOnBlock(MBB);
  return Changed;
}

/// For each check load, find the last write of its register before it. If that
/// write is not an advanced load of the same address register, make the check
/// load a plain load.
bool IA64CheckLoadFixup::runOnMachineFunction(MachineFunction &MF) {
  const TargetInstrInfo *TII = MF.getSubtarget().getInstrInfo();
  TRI = MF.getSubtarget().getRegisterInfo();
  bool Changed = false;
  for (MachineBasicBlock &MBB : MF) {
    for (MachineInstr &MI : MBB) {
      const IA64SpecLoad *Ops = findSpecLoadByCheck(MI.getOpcode());
      if (!Ops)
        continue;
      Register Dst = MI.getOperand(0).getReg();
      Register Addr = MI.getOperand(2).getReg();
      bool Good = isCheckedBy(MI, *Ops, Dst, Addr);
      if (Good)
        continue;
      LLVM_DEBUG(dbgs() << "Plain load again: " << MI);
      MI.untieRegOperand(1);
      MI.removeOperand(1);
      MI.setDesc(TII->get(Ops->Plain));
      ++NumDemoted;
      Changed = true;
    }
  }
  return Changed;
}

/// True if the last write of \p Dst before the check load \p Check is the
/// advanced load (ld.a or ld.sa) of \p Ops from the same address \p Addr.
/// The search goes back through blocks that have one predecessor, because
/// IA64RegionSchedule puts an ld.sa in the block before the check.
bool IA64CheckLoadFixup::isCheckedBy(const MachineInstr &Check,
                                     const IA64SpecLoad &Ops, Register Dst,
                                     Register Addr) const {
  const MachineBasicBlock *MBB = Check.getParent();
  MachineBasicBlock::const_reverse_iterator I = Check.getReverseIterator();
  ++I;
  for (unsigned Blocks = 0;;) {
    for (MachineBasicBlock::const_reverse_iterator E = MBB->rend(); I != E;
         ++I) {
      if (I->isDebugInstr())
        continue;
      if (I->isCall() || I->isInlineAsm())
        return false;
      if (!I->modifiesRegister(Dst, TRI)) {
        // The address must not change between the two loads.
        if (I->modifiesRegister(Addr, TRI))
          return false;
        continue;
      }
      return (I->getOpcode() == Ops.Advanced ||
              I->getOpcode() == Ops.SpecAdvanced) &&
             I->getOperand(1).getReg() == Addr;
    }
    if (MBB->pred_size() != 1 || ++Blocks > 4)
      return false;
    MBB = *MBB->pred_begin();
    I = MBB->rbegin();
  }
}

bool IA64IntControlSpec::runOnMachineFunction(MachineFunction &MF) {
  if (!IntControlSpec || skipFunction(MF.getFunction()))
    return false;
  TII = MF.getSubtarget().getInstrInfo();
  TRI = MF.getSubtarget().getRegisterInfo();
  MRI = &MF.getRegInfo();
  if (!MRI->tracksLiveness())
    return false;
  const MachineBranchProbabilityInfo &MBPI =
      getAnalysis<MachineBranchProbabilityInfoWrapperPass>().getMBPI();
  bool Changed = false;
  for (MachineBasicBlock &MBB : MF) {
    if (MBB.succ_size() != 2 || MBB.hasEHPadSuccessor())
      continue;
    // The branch must be a plain conditional branch that the pass can see.
    MachineBasicBlock *TBB = nullptr, *FBB = nullptr;
    SmallVector<MachineOperand, 4> Cond;
    if (TII->analyzeBranch(MBB, TBB, FBB, Cond) || Cond.empty())
      continue;
    MachineBasicBlock *A = *MBB.succ_begin(), *B = *std::next(MBB.succ_begin());
    if (MBPI.getEdgeProbability(&MBB, B) > MBPI.getEdgeProbability(&MBB, A))
      std::swap(A, B);
    // Only the likely successor, and only if it has no other predecessor.
    if (A == &MBB || A->pred_size() != 1 || A->isEHPad())
      continue;
    Changed |= speculateInto(MBB, *A, *B);
  }
  return Changed;
}

bool IA64IntControlSpec::speculateInto(MachineBasicBlock &MBB,
                                       MachineBasicBlock &Succ,
                                       MachineBasicBlock &Other) {
  MachineBasicBlock::iterator InsertPt = MBB.getFirstTerminator();
  // The registers that the terminators read or write.
  auto UsedByTerminators = [&](Register R) {
    for (MachineInstr &T : MBB.terminators())
      if (T.readsRegister(R, TRI) || T.modifiesRegister(R, TRI))
        return true;
    return false;
  };
  // The registers that the instructions above the load in Succ read or
  // write.
  SmallVector<const MachineInstr *, 16> Above;
  auto TouchedAbove = [&](Register R, bool WritesOnly) {
    for (const MachineInstr *I : Above)
      if (I->modifiesRegister(R, TRI) ||
          (!WritesOnly && I->readsRegister(R, TRI)))
        return true;
    return false;
  };
  unsigned Moved = 0;
  bool Changed = false;
  for (MachineBasicBlock::iterator I = Succ.begin(), E = Succ.end();
       I != E && Moved < MaxIntSpecPerBlock;) {
    MachineInstr &MI = *I++;
    if (MI.isDebugInstr())
      continue;
    // Stop at the first store, call, ordered access or side effect: a load
    // after it must stay there.
    if (MI.mayStore() || isBarrier(MI) || MI.isPHI())
      break;
    const IA64SpecLoad *Ops = findSpecLoadByPlain(MI.getOpcode());
    bool Candidate =
        Ops && !Ops->IsFP && MI.hasOneMemOperand() && !MI.hasOrderedMemoryRef();
    if (Candidate) {
      Register Dst = MI.getOperand(0).getReg();
      Register Addr = MI.getOperand(1).getReg();
      // A register can hold the speculative value if it is dead at the end
      // of MBB and on the other path, and nothing in Succ above the load
      // uses it.
      auto IsFree = [&](Register R) {
        if (MRI->isReserved(R) || TouchedAbove(R, false) ||
            UsedByTerminators(R))
          return false;
        for (MCRegAliasIterator AI(R, TRI, true); AI.isValid(); ++AI)
          if (Other.isLiveIn(*AI) || Succ.isLiveIn(*AI))
            return false;
        return true;
      };
      // The address must be ready at the end of MBB.
      Candidate = !TouchedAbove(Addr, true) && !UsedByTerminators(Addr);
      Register Spec;
      if (Candidate && Dst != Addr && IsFree(Dst))
        Spec = Dst;
      // Else use a free scratch register (r2, r3, r8-r11, r14-r31) and copy
      // it to Dst after the check.
      static constexpr MCPhysReg Scratch[] = {
          IA64::r2,  IA64::r3,  IA64::r8,  IA64::r9,  IA64::r10, IA64::r11,
          IA64::r14, IA64::r15, IA64::r16, IA64::r17, IA64::r18, IA64::r19,
          IA64::r20, IA64::r21, IA64::r22, IA64::r23, IA64::r24, IA64::r25,
          IA64::r26, IA64::r27, IA64::r28, IA64::r29, IA64::r30, IA64::r31};
      for (MCPhysReg R : Scratch) {
        if (!Candidate || Spec)
          break;
        if (R != Addr && IsFree(R))
          Spec = R;
      }
      if (Spec) {
        DebugLoc DL = MI.getDebugLoc();
        BuildMI(MBB, InsertPt, DL, TII->get(Ops->SpecAdvanced), Spec)
            .addReg(Addr)
            .cloneMemRefs(MI);
        // The check has the old value as a tied input. A later load that
        // uses the register as its address must stay below the check.
        MachineBasicBlock::iterator At = MI.getIterator();
        MachineInstr *Check = BuildMI(Succ, At, DL, TII->get(Ops->Check), Spec)
                                  .addReg(Spec)
                                  .addReg(Addr)
                                  .cloneMemRefs(MI);
        Above.push_back(Check);
        if (Spec != Dst && !renameUses(Succ, std::next(At), Dst, Spec)) {
          // Copies are already expanded: emit the move itself.
          TII->copyPhysReg(Succ, At, DL, Dst, Spec, /*KillSrc=*/true);
          Above.push_back(&*std::prev(At));
        }
        MI.eraseFromParent();
        Succ.addLiveIn(Spec);
        Succ.sortUniqueLiveIns();
        ++Moved;
        ++NumIntSpec;
        Changed = true;
        LLVM_DEBUG(dbgs() << "ld.sa into " << printMBBReference(MBB) << "\n");
        continue;
      }
    }
    Above.push_back(&MI);
  }
  return Changed;
}

bool IA64IntControlSpec::renameUses(MachineBasicBlock &MBB,
                                    MachineBasicBlock::iterator From,
                                    Register Dst, Register Spec) {
  SmallVector<MachineOperand *, 8> Uses;
  bool Redefined = false;
  for (MachineBasicBlock::iterator I = From, E = MBB.end(); I != E; ++I) {
    if (I->isDebugInstr())
      continue;
    if (I->isCall() || I->isInlineAsm())
      return false;
    for (unsigned OpIdx = 0, N = I->getNumOperands(); OpIdx != N; ++OpIdx) {
      MachineOperand &MO = I->getOperand(OpIdx);
      if (!MO.isReg() || MO.isDef() || !TRI->regsOverlap(MO.getReg(), Dst))
        continue;
      // An implicit or restricted operand cannot change its register.
      const TargetRegisterClass *RC =
          OpIdx < I->getDesc().getNumOperands()
              ? TII->getRegClass(I->getDesc(), OpIdx)
              : nullptr;
      if (MO.isImplicit() || MO.getReg() != Dst || !RC || !RC->contains(Spec))
        return false;
      Uses.push_back(&MO);
    }
    if (I->modifiesRegister(Dst, TRI)) {
      Redefined = true;
      break;
    }
    if (I->modifiesRegister(Spec, TRI) || I->readsRegister(Spec, TRI))
      return false;
  }
  if (!Redefined)
    for (MachineBasicBlock *S : MBB.successors())
      for (MCRegAliasIterator AI(Dst, TRI, true); AI.isValid(); ++AI)
        if (S->isLiveIn(*AI))
          return false;
  for (MachineOperand *MO : Uses) {
    MO->setReg(Spec);
    MO->setIsKill(false);
  }
  return true;
}

/// Make the pass that moves integer loads above branches.
FunctionPass *llvm::createIA64IntControlSpecPass() {
  return new IA64IntControlSpec();
}

/// Make the pass that moves loads above stores.
FunctionPass *llvm::createIA64DataSpeculationPass() {
  return new IA64DataSpeculation();
}

/// Make the pass that checks the check loads after register allocation.
FunctionPass *llvm::createIA64CheckLoadFixupPass() {
  return new IA64CheckLoadFixup();
}
