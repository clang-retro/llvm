//===-- IA64Bundling.cpp - IA-64 instruction bundling pass. --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Add stops (;;) where required to prevent read-after-write and write-after-
// write dependencies for registers. The architecture allows some RAW pairs in
// one instruction group, and this pass uses them as the assembler's
// dependency checks (IA64DepCheck) do:
//   - an integer compare (or any predicate write that is not an FP compare)
//     and a branch on its predicate;
//   - a move to a branch register (b6, rp) and a branch through it;
//   - a move to ar.pfs and a return.
// Two instructions whose qualifying predicates are the two targets of one
// compare (a compare with two targets, IA64PairForms) are mutually
// exclusive: only one of them executes. They can write and read the same
// register in one group. The old value that a predicated form reads (its
// tied operand) is not a read in the hardware. Parallel compares of one type
// (and or or) can write the same predicate in one group.
//
// The object streamer forms the bundles; this pass only inserts stop bits.
//
//===----------------------------------------------------------------------===//

#include "IA64.h"
#include "IA64RegisterInfo.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/TargetInstrInfo.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"

using namespace llvm;

#define DEBUG_TYPE "ia64-bundling"

STATISTIC(StopBitsAdded, "Number of stop bits added");

namespace {
struct IA64BundlingPass : public MachineFunctionPass {
  static char ID;

  IA64BundlingPass() : MachineFunctionPass(ID) {}

  StringRef getPassName() const override {
    return "IA64 (Itanium) Bundling Pass";
  }

  bool runOnMachineBasicBlock(MachineBasicBlock &MBB);

  bool runOnMachineFunction(MachineFunction &F) override {
    TII = F.getSubtarget().getInstrInfo();
    RSEWrite = false;
    bool Changed = false;
    for (MachineBasicBlock &MBB : F)
      Changed |= runOnMachineBasicBlock(MBB);
    return Changed;
  }

private:
  const TargetInstrInfo *TII = nullptr;

  /// The kind of the instruction that wrote a pending register. It selects
  /// the RAW exceptions.
  enum WriterKind : uint8_t {
    PlainWriter,
    IntPredWriter, // A predicate write that is not an FP compare.
    MovToBR,       // A move to a branch register.
    MovToPFS,      // A move to ar.pfs.
    ParAndWriter,  // An and-type parallel compare.
    ParOrWriter,   // An or-type parallel compare.
  };

  /// A register write that no stop separates yet from the next
  /// instructions: the kind of its writer, and the qualifying predicate of
  /// the writer (0 if it has none).
  struct PendingWrite {
    WriterKind Kind;
    unsigned QP;
  };

  // Ugly carried state, but pending writes can cross basic blocks. Taken
  // branches end instruction groups, so only fallthrough code matters.
  DenseMap<unsigned, PendingWrite> PendingRegWrites;

  /// The writes of the current block since its last stop.
  DenseMap<unsigned, PendingWrite> BlockWrites;

  /// For each predicate that a compare with two targets wrote in this
  /// block, the other target, until an instruction writes one of them.
  DenseMap<unsigned, unsigned> Mutex;

  /// Return the qualifying predicate of \p MI, or 0 if it has none.
  static unsigned qualifyingPred(const MachineInstr &MI);
  /// Record the predicate writes of \p MI in Mutex.
  void updateMutex(const MachineInstr &MI);

  /// Return the writer kind of \p MI for its def \p Reg.
  WriterKind writerKind(const MachineInstr &MI, Register Reg) const;
  /// True if \p MI can read \p Reg in the group in which a writer of kind
  /// \p K wrote it.
  static bool isAllowedRAW(const MachineInstr &MI, Register Reg, WriterKind K);

  // Likewise carried across blocks: an alloc writes the RSE/CFM and must be
  // separated from a later call by a stop. The alloc commonly lives in the
  // entry block while the first call sits in a fall-through successor (e.g.
  // alloc in the prologue, first call in the next block), so a per-block flag
  // would lose the pending alloc at the block boundary and skip the required
  // stop. Reset only at function entry and when a stop is emitted below.
  bool RSEWrite = false;
};
char IA64BundlingPass::ID = 0;
} // end anonymous namespace

/// createIA64BundlingPass - Returns a pass that adds STOP (;;) instructions
/// where inter-instruction register dependencies require them.
FunctionPass *llvm::createIA64BundlingPass() { return new IA64BundlingPass(); }

IA64BundlingPass::WriterKind
IA64BundlingPass::writerKind(const MachineInstr &MI, Register Reg) const {
  // Only a compare, tbit or tnat writes its predicate target explicitly.
  // 'mov pr = ...' and 'mov pr.rot = ...' write the predicates implicitly,
  // and a branch cannot read their result in the same group.
  if (IA64::QPRRegClass.contains(Reg) &&
      llvm::any_of(MI.explicit_operands(), [Reg](const MachineOperand &MO) {
        return MO.isReg() && MO.isDef() && MO.getReg() == Reg;
      })) {
    switch (IA64::getParCmpType(MI.getDesc())) {
    case IA64::ParCmpAnd:
      return ParAndWriter;
    case IA64::ParCmpOr:
      return ParOrWriter;
    case IA64::ParCmpNone:
      break;
    }
    // fcmp and fclass (F unit) read FP registers; their predicates need a
    // stop before a branch.
    for (const MachineOperand &MO : MI.uses())
      if (MO.isReg() && MO.getReg() && IA64::FPRegClass.contains(MO.getReg()))
        return PlainWriter;
    return IntPredWriter;
  }
  if (MI.isCall())
    return PlainWriter;
  if (Reg == IA64::rp || Reg == IA64::B6)
    return MovToBR;
  if (Reg == IA64::AR_PFS)
    return MovToPFS;
  return PlainWriter;
}

bool IA64BundlingPass::isAllowedRAW(const MachineInstr &MI, Register Reg,
                                    WriterKind K) {
  // chk.s is an M-unit check, not a B-unit branch: the ISA does not let it
  // read a predicate from a compare in the same group.
  bool IsBranch = (MI.isBranch() || MI.isCall() || MI.isReturn()) &&
                  MI.getOpcode() != IA64::CHK_S_GR &&
                  MI.getOpcode() != IA64::CHK_S_FR;
  switch (K) {
  case IntPredWriter:
  case ParAndWriter:
  case ParOrWriter:
    return IsBranch;
  case MovToBR:
    return IsBranch;
  case MovToPFS:
    return MI.isReturn();
  case PlainWriter:
    return false;
  }
  llvm_unreachable("unknown writer kind");
}

unsigned IA64BundlingPass::qualifyingPred(const MachineInstr &MI) {
  if (IA64::getPredFormByPred(MI.getOpcode()))
    return MI.getOperand(MI.getNumExplicitOperands() - 1).getReg().id();
  if (MI.getOpcode() == IA64::CMOV || MI.getOpcode() == IA64::CFMOV)
    return MI.getOperand(3).getReg().id();
  return 0;
}

void IA64BundlingPass::updateMutex(const MachineInstr &MI) {
  for (const MachineOperand &MO : MI.defs()) {
    if (!MO.isReg() || !IA64::QPRRegClass.contains(MO.getReg()))
      continue;
    unsigned R = MO.getReg().id();
    auto It = Mutex.find(R);
    if (It != Mutex.end()) {
      unsigned Other = It->second;
      Mutex.erase(It);
      Mutex.erase(Other);
    }
    // A pending write under the old value of R is not exclusive with
    // anything that the new value predicates.
    for (DenseMap<unsigned, PendingWrite> *Writes :
         {&PendingRegWrites, &BlockWrites})
      for (auto &[Reg, W] : *Writes)
        if (W.QP == R)
          W.QP = 0;
  }
  if (IA64::getPairFormByPair(MI.getOpcode())) {
    unsigned A = MI.getOperand(0).getReg().id();
    unsigned B = MI.getOperand(1).getReg().id();
    if (A != B && A != IA64::p0 && B != IA64::p0) {
      Mutex[A] = B;
      Mutex[B] = A;
    }
  }
}

bool IA64BundlingPass::runOnMachineBasicBlock(MachineBasicBlock &MBB) {
  bool Changed = false;
  // A relation of two predicates holds on every path into the block only
  // if the block finds it again.
  Mutex.clear();

  // The pending writes come from the block before, on the fall-through path.
  // If that block does not fall through into this one, no path brings them:
  // every path comes in through a taken branch, which ends the group.
  MachineBasicBlock *Prev = MBB.getPrevNode();
  if (!Prev || !Prev->isSuccessor(&MBB) || !Prev->canFallThrough()) {
    PendingRegWrites.clear();
    RSEWrite = false;
  }

  // A taken branch ends an instruction group. So in a block that a branch
  // goes to (a loop header, for example), a stop at the top of the block
  // costs nothing on the paths that come in through a branch. When a write
  // from the block before (on the fall-through path) conflicts with an
  // instruction in this block, the stop goes at the top. Else it would split
  // a group in the block on every path, such as each iteration of a loop.
  bool IsBranchTarget =
      llvm::any_of(MBB.predecessors(), [&](const MachineBasicBlock *P) {
        return P != MBB.getPrevNode();
      });
  bool StopInBlock = false;
  // The writes of this block since its last stop, and its alloc.
  BlockWrites.clear();
  bool BlockRSEWrite = false;

  // True if \p MI reads or writes a register in \p Writes (that is, not yet
  // separated from its writer by a stop), or is a call after an alloc.
  auto Conflicts = [&](const MachineInstr &MI,
                       const DenseMap<unsigned, PendingWrite> &Writes,
                       bool RSE) {
    if (RSE && MI.isCall())
      return true;
    // 'mov rN = pr' reads all the predicates, which its operands do not
    // show.
    if (MI.getOpcode() == IA64::SPILL_ALL_PREDICATES_TO_GR &&
        llvm::any_of(Writes, [](const auto &W) {
          return IA64::QPRRegClass.contains(W.first);
        }))
      return true;
    unsigned QP = qualifyingPred(MI);
    // The writer kind that lets a parallel compare write its target again.
    IA64::ParCmpType PT = IA64::getParCmpType(MI.getDesc());
    WriterKind SameType = PT == IA64::ParCmpAnd  ? ParAndWriter
                          : PT == IA64::ParCmpOr ? ParOrWriter
                                                 : PlainWriter;
    for (const MachineOperand &MO : MI.operands()) {
      if (!MO.isReg() || !MO.getReg())
        continue;
      // The old value of a predicated form is not read.
      if (QP && MO.isUse() && MO.isTied())
        continue;
      // br.ctop and br.wtop rename the rotating registers after their group:
      // a write of a rotating register in the same group goes to the old
      // name.
      if (MO.isDef() && MO.isImplicit() &&
          (MI.getOpcode() == IA64::BR_CTOP || MI.getOpcode() == IA64::BR_WTOP))
        continue;
      auto It = Writes.find(MO.getReg());
      if (It == Writes.end())
        continue;
      // Only one of two mutually exclusive instructions executes.
      if (QP && It->second.QP && Mutex.lookup(QP) == It->second.QP)
        continue;
      // A parallel compare after one of the same type: the target and its
      // old value (the tied operand) are not a conflict.
      if (SameType != PlainWriter && It->second.Kind == SameType &&
          MO.getReg() == MI.getOperand(0).getReg())
        continue;
      if (MO.isDef() || !isAllowedRAW(MI, MO.getReg(), It->second.Kind))
        return true;
    }
    return false;
  };

  for (MachineBasicBlock::iterator I = MBB.begin(); I != MBB.end();) {
    MachineInstr &MI = *I;
    ++I;

    // A debug value or another meta instruction makes no code. Its register
    // operands are not reads or writes, and must not add a stop: else code
    // with debug information is not the same as code without it.
    if (MI.isMetaInstruction())
      continue;

    // Inline assembly can hold more than one instruction, and its operands
    // do not show all the registers that it reads and writes. Put a stop
    // before and after it, so that it is a group of its own. clrrrb must be
    // the last instruction of its group, and it changes the names of the
    // rotating registers for the next group: it also gets a group of its own.
    if (MI.isInlineAsm() || MI.getOpcode() == IA64::CLRRRB) {
      if (!PendingRegWrites.empty() || RSEWrite)
        BuildMI(MBB, MI, MI.getDebugLoc(), TII->get(IA64::STOP));
      BuildMI(MBB, I, MI.getDebugLoc(), TII->get(IA64::STOP));
      PendingRegWrites.clear();
      BlockWrites.clear();
      RSEWrite = BlockRSEWrite = false;
      StopInBlock = true;
      StopBitsAdded += 2;
      Changed = true;
      continue;
    }

    if (Conflicts(MI, PendingRegWrites, RSEWrite)) {
      if (IsBranchTarget && !StopInBlock &&
          !Conflicts(MI, BlockWrites, BlockRSEWrite)) {
        // The conflict is with the block before: put the stop at the top.
        BuildMI(MBB, MBB.begin(), MI.getDebugLoc(), TII->get(IA64::STOP));
        PendingRegWrites = BlockWrites;
        RSEWrite = BlockRSEWrite;
      } else {
        // Insert a stop before this instruction and reset the pending set to
        // this instruction's writes.
        BuildMI(MBB, MI, MI.getDebugLoc(), TII->get(IA64::STOP));
        PendingRegWrites.clear();
        BlockWrites.clear();
        RSEWrite = BlockRSEWrite = false;
      }
      StopInBlock = true;
      Changed = true;
      ++StopBitsAdded;
    }
    // Accumulate this instruction's writes.
    unsigned QP = qualifyingPred(MI);
    for (const MachineOperand &MO : MI.operands())
      if (MO.isReg() && MO.isDef() && MO.getReg()) {
        PendingWrite W = {writerKind(MI, MO.getReg()), QP};
        // Two writes in one group: they are mutually exclusive. Keep the
        // predicate only if both have it, so that a later write conflicts
        // with one of them.
        auto It = PendingRegWrites.find(MO.getReg());
        if (It != PendingRegWrites.end() && It->second.QP != QP)
          W.QP = 0;
        PendingRegWrites[MO.getReg()] = W;
        BlockWrites[MO.getReg()] = W;
      }
    // 'mov pr = rN' writes all the predicates, which its operands do not
    // show.
    if (MI.getOpcode() == IA64::FILL_ALL_PREDICATES_FROM_GR)
      for (MCPhysReg R : IA64::QPRRegClass) {
        PendingRegWrites[R] = {PlainWriter, QP};
        BlockWrites[R] = {PlainWriter, QP};
      }
    updateMutex(MI);

    // An alloc writes into the RSE and has to be separated from calls.
    if (MI.getOpcode() == IA64::ALLOC)
      RSEWrite = BlockRSEWrite = true;
  }

  return Changed;
}
