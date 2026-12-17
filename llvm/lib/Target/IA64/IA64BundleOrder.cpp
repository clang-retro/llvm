//===-- IA64BundleOrder.cpp - Order instructions for fewer bundles --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The object streamer packs the instructions into bundles in their order (see
// IA64Bundle.h). An instruction that does not fit the next slot makes nops.
// This pass runs after IA64Bundling, when the stops are known. In each
// instruction group (the instructions between two stops) it can change the
// order of the instructions, so that the packer makes fewer bundles.
//
// The order in a group can change only where the result is the same:
//   - Two instructions that use the same register (one of them writes it)
//     keep their order. A read before a write in a group reads the old value
//     (WAR is allowed); the other order is a RAW dependency.
//   - Two memory operations keep their order, except two loads.
//   - Branches, calls, instructions with side effects, instructions with an
//     ordered memory reference, and frame setup and frame destroy
//     instructions keep their position against all others. The unwind
//     directives come before the frame instructions, and the AsmPrinter
//     writes .body before the first instruction that is not frame setup.
// The pass does not change a group that has inline assembly, a label, a CFI
// instruction, or an instruction that the encoder does not know. A debug
// instruction moves with the instruction before it.
//
// The order comes from a greedy search: for each position in the group, the
// pass tries each ready instruction, puts the remaining instructions in their
// old order, and counts the bundles with the packer of the streamer. It keeps
// the instruction that gives the fewest bundles; on a tie, the first in the
// old order. Because the old order is always one of the tries, the number of
// bundles never increases.
//
//===----------------------------------------------------------------------===//

#include "IA64.h"
#include "MCTargetDesc/IA64Bundle.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/TargetRegisterInfo.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"
#include "llvm/Support/CommandLine.h"

using namespace llvm;

#define DEBUG_TYPE "ia64-bundle-order"

STATISTIC(GroupsChanged, "Number of instruction groups with a new order");
STATISTIC(BundlesSaved, "Number of bundles that the new orders save");

static cl::opt<bool>
    EnableBundleOrder("ia64-bundle-order", cl::Hidden, cl::init(true),
                      cl::desc("Order the instructions of each IA-64 "
                               "instruction group for fewer bundles"));

namespace {

/// The largest group that the pass changes. The search is quadratic in the
/// size of the group.
constexpr unsigned MaxGroupSize = 32;

/// The largest group for which the pass tries all the allowed orders after
/// the greedy search (at most 5! = 120 orders). For larger groups the greedy
/// order is kept: on 80 libm files, a search of larger groups saved only 4
/// bundles of 8,656, and the pass took two times as long.
constexpr unsigned MaxFullSearchSize = 5;

/// One instruction of a block, for the packer.
struct Item {
  MachineInstr *MI = nullptr;
  IA64::SlotNeed Need;
  /// A stop follows this instruction.
  bool StopAfter = false;
  /// The slot need, for the packer.
  const IA64::SlotNeed &need() const { return Need; }
};

/// A group: the items [Begin, End) of the block, between two stops.
struct Group {
  unsigned Begin = 0;
  unsigned End = 0;
  /// False if the pass must not change the order of this group.
  bool CanReorder = true;
};

/// A part of a block that the packer sees as one sequence: the part between
/// two labels or inline assembly statements.
struct Segment {
  SmallVector<Item, 64> Items;
  SmallVector<Group, 16> Groups;
  /// For each item: the item and the meta instructions (debug values) after
  /// it, which move with it.
  SmallVector<SmallVector<MachineInstr *, 2>, 64> Attached;
};

struct IA64BundleOrder : public MachineFunctionPass {
  static char ID;

  IA64BundleOrder() : MachineFunctionPass(ID) {}

  /// Return the name of the pass.
  StringRef getPassName() const override {
    return "IA64 (Itanium) bundle order";
  }

  /// Order the groups of each block of \p MF.
  bool runOnMachineFunction(MachineFunction &MF) override;

private:
  const TargetRegisterInfo *TRI = nullptr;

  /// Order the groups of \p MBB.
  bool runOnBlock(MachineBasicBlock &MBB);
  /// Order the groups of segment \p Seg of \p MBB, then clear \p Seg.
  bool orderSegment(MachineBasicBlock &MBB, Segment &Seg);
  /// True if \p Later must stay after \p Earlier in a group.
  bool mustKeepOrder(const MachineInstr &Earlier,
                     const MachineInstr &Later) const;
  /// Find a better order for group \p G of \p Items and write it into
  /// \p Items. Return the number of bundles saved. \p From is the start of a
  /// bundle at or before the group; the groups of a block go in their order,
  /// and \p From moves forward with them.
  unsigned orderGroup(SmallVectorImpl<Item> &Items, const Group &G,
                      unsigned &From);
};

char IA64BundleOrder::ID = 0;

} // end anonymous namespace

/// Make a pass that orders the instructions of each group for fewer bundles.
FunctionPass *llvm::createIA64BundleOrderPass() {
  return new IA64BundleOrder();
}

/// True if \p MI keeps its position against all the other instructions of
/// its group.
static bool isBarrier(const MachineInstr &MI) {
  return MI.isBranch() || MI.isCall() || MI.isReturn() || MI.isTerminator() ||
         MI.hasUnmodeledSideEffects() || MI.hasOrderedMemoryRef() ||
         MI.getFlag(MachineInstr::FrameSetup) ||
         MI.getFlag(MachineInstr::FrameDestroy);
}

bool IA64BundleOrder::mustKeepOrder(const MachineInstr &Earlier,
                                    const MachineInstr &Later) const {
  if (isBarrier(Earlier) || isBarrier(Later))
    return true;
  bool EarlierMem = Earlier.mayLoadOrStore();
  bool LaterMem = Later.mayLoadOrStore();
  if (EarlierMem && LaterMem && (Earlier.mayStore() || Later.mayStore()))
    return true;
  // A register that one of the two writes and the other uses.
  for (const MachineOperand &A : Earlier.operands()) {
    if (!A.isReg() || !A.getReg())
      continue;
    for (const MachineOperand &B : Later.operands()) {
      if (!B.isReg() || !B.getReg() || !(A.isDef() || B.isDef()))
        continue;
      if (TRI->regsOverlap(A.getReg(), B.getReg()))
        return true;
    }
  }
  return false;
}

unsigned IA64BundleOrder::orderGroup(SmallVectorImpl<Item> &Items,
                                     const Group &G, unsigned &From) {
  unsigned N = G.End - G.Begin;

  // Pred[I] has bit J set if item J of the group must come before item I.
  SmallVector<uint32_t, MaxGroupSize> Pred(N, 0);
  for (unsigned I = 0; I != N; ++I)
    for (unsigned J = 0; J != I; ++J)
      if (mustKeepOrder(*Items[G.Begin + J].MI, *Items[G.Begin + I].MI))
        Pred[I] |= 1u << J;

  // The packer is greedy from the start of the block, and a bundle sees at
  // most three items. So a bundle that starts three or more items before the
  // group does not change. The count starts at the first bundle that can
  // change, and ends at the end of the next group, where the packer is in
  // step again with high probability. The items before the group do not
  // change any more, so From only moves forward.
  while (From + 3 <= G.Begin) {
    IA64::BundleFill F;
    if (!IA64::chooseBundle(ArrayRef<Item>(Items), From, F))
      return 0;
    From += F.Count;
  }
  unsigned To = G.End;
  while (To < Items.size() && !Items[To].StopAfter)
    ++To;
  To = std::min<unsigned>(To + 1, Items.size());

  // The stop of the group is after its last instruction, whichever it is.
  bool EndStop = Items[G.End - 1].StopAfter;

  // Cost of the window with the group in order Order.
  SmallVector<Item, 64> Window(Items.begin() + From, Items.begin() + To);
  auto Cost = [&](ArrayRef<unsigned> Order) {
    for (unsigned K = 0; K != N; ++K) {
      Item &W = Window[G.Begin - From + K];
      W = Items[G.Begin + Order[K]];
      W.StopAfter = K == N - 1 && EndStop;
    }
    return IA64::countBundles(ArrayRef<Item>(Window));
  };

  SmallVector<unsigned, MaxGroupSize> Order, Trial;
  for (unsigned I = 0; I != N; ++I)
    Order.push_back(I);
  unsigned OldCost = Cost(Order);
  unsigned BestCost = OldCost;

  if (N <= MaxFullSearchSize) {
    // A small group: try all the allowed orders in an order that starts
    // with the old order. Keep the first order with the fewest bundles.
    SmallVector<unsigned, MaxGroupSize> Path;
    auto Search = [&](auto &Self, uint32_t Done) -> void {
      if (Path.size() == N) {
        unsigned C = Cost(Path);
        if (C < BestCost) {
          BestCost = C;
          Order.assign(Path.begin(), Path.end());
        }
        return;
      }
      for (unsigned I = 0; I != N; ++I) {
        if ((Done & (1u << I)) || (Pred[I] & Done) != Pred[I])
          continue;
        Path.push_back(I);
        Self(Self, Done | (1u << I));
        Path.pop_back();
      }
    };
    Search(Search, 0);
  } else {
    // A larger group: the greedy search.
    uint32_t Placed = 0;
    for (unsigned Pos = 0; Pos != N; ++Pos) {
      // The old order of the items that are not placed yet.
      SmallVector<unsigned, MaxGroupSize> Rest;
      for (unsigned I = 0; I != N; ++I)
        if (!(Placed & (1u << I)))
          Rest.push_back(I);
      unsigned Choice = Rest.front();
      for (unsigned C : Rest) {
        if ((Pred[C] & Placed) != Pred[C])
          continue;
        if (C == Rest.front())
          continue; // That try is the current best order.
        Trial.assign(Order.begin(), Order.begin() + Pos);
        Trial.push_back(C);
        for (unsigned R : Rest)
          if (R != C)
            Trial.push_back(R);
        unsigned TrialCost = Cost(Trial);
        if (TrialCost < BestCost) {
          BestCost = TrialCost;
          Choice = C;
        }
      }
      // Order[0, Pos) is placed; the rest stays in its old order.
      Order.resize(Pos);
      Order.push_back(Choice);
      for (unsigned R : Rest)
        if (R != Choice)
          Order.push_back(R);
      Placed |= 1u << Choice;
    }
  }

  if (BestCost >= OldCost)
    return 0;

  SmallVector<Item, MaxGroupSize> Old(Items.begin() + G.Begin,
                                      Items.begin() + G.End);
  for (unsigned K = 0; K != N; ++K) {
    Items[G.Begin + K] = Old[Order[K]];
    Items[G.Begin + K].StopAfter = K == N - 1 && EndStop;
  }
  return OldCost - BestCost;
}

bool IA64BundleOrder::orderSegment(MachineBasicBlock &MBB, Segment &Seg) {
  bool Changed = false;
  unsigned From = 0;
  SmallVectorImpl<Item> &Items = Seg.Items;
  for (const Group &G : Seg.Groups) {
    if (!G.CanReorder || G.End - G.Begin > MaxGroupSize)
      continue;
    unsigned Saved = orderGroup(Items, G, From);
    if (!Saved)
      continue;
    // Move the instructions of the group into the new order, each with the
    // meta instructions after it. The group ends before its stop, or before
    // the instruction that ends the segment.
    MachineBasicBlock::iterator InsertPt =
        std::next(Seg.Attached[G.End - 1].back()->getIterator());
    SmallVector<SmallVector<MachineInstr *, 2>, MaxGroupSize> Old(
        Seg.Attached.begin() + G.Begin, Seg.Attached.begin() + G.End);
    for (unsigned K = G.Begin; K != G.End; ++K) {
      for (auto &A : Old) {
        if (A.front() != Items[K].MI)
          continue;
        for (MachineInstr *MI : A)
          MBB.splice(InsertPt, &MBB, MI->getIterator());
        Seg.Attached[K] = A;
        break;
      }
    }
    ++GroupsChanged;
    BundlesSaved += Saved;
    Changed = true;
  }
  Seg = Segment();
  return Changed;
}

bool IA64BundleOrder::runOnBlock(MachineBasicBlock &MBB) {
  bool Changed = false;
  Segment Seg;
  Group Cur;
  // End the current group at the current item.
  auto CloseGroup = [&]() {
    Cur.End = Seg.Items.size();
    if (Cur.End - Cur.Begin >= 2)
      Seg.Groups.push_back(Cur);
    Cur = Group();
    Cur.Begin = Seg.Items.size();
  };

  for (MachineInstr &MI : llvm::make_early_inc_range(MBB)) {
    if (MI.getOpcode() == IA64::STOP) {
      if (Cur.Begin != Seg.Items.size())
        Seg.Items.back().StopAfter = true;
      CloseGroup();
      continue;
    }
    if (MI.isInlineAsm() || MI.isLabel()) {
      // The pass cannot see the slots of inline assembly, and the streamer
      // ends its bundles at a label. Order the segment before it, and start
      // a new segment after it.
      Cur.CanReorder = false;
      CloseGroup();
      Changed |= orderSegment(MBB, Seg);
      Cur = Group();
      continue;
    }
    if (MI.isCFIInstruction() || MI.isBundle())
      Cur.CanReorder = false;
    if (MI.isMetaInstruction()) {
      // A meta instruction moves with the item before it. Before the first
      // item of a group, it stays where it is.
      if (Cur.Begin != Seg.Items.size())
        Seg.Attached.back().push_back(&MI);
      continue;
    }
    Item It;
    It.MI = &MI;
    unsigned Dst = 0, Src = 0;
    if (MI.getOpcode() == IA64::MOV) {
      Dst = MI.getOperand(0).getReg().id();
      Src = MI.getOperand(1).getReg().id();
    }
    if (!IA64::getSlotNeed(MI.getOpcode(), Dst, Src, It.Need)) {
      // Not known to the encoder: count it as an instruction that can go in
      // any slot, and do not change its group.
      It.Need.Unit = IA64::UnitAny;
      Cur.CanReorder = false;
    }
    Seg.Items.push_back(It);
    Seg.Attached.push_back({&MI});
  }
  CloseGroup();
  Changed |= orderSegment(MBB, Seg);
  return Changed;
}

bool IA64BundleOrder::runOnMachineFunction(MachineFunction &MF) {
  if (!EnableBundleOrder || skipFunction(MF.getFunction()))
    return false;
  TRI = MF.getSubtarget().getRegisterInfo();
  bool Changed = false;
  for (MachineBasicBlock &MBB : MF)
    Changed |= runOnBlock(MBB);
  return Changed;
}
