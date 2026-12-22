//===-- SuperHConstantIslandPass.cpp - Literal pools and long branches ----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// SuperH loads constants from the code with PC-relative loads:
//
//   mov.l @(disp,pc),rn   (PC & ~3) + 4 + disp * 4,  disp 0 to 255
//   mova  @(disp,pc),r0   the same address
//   mov.w @(disp,pc),rn   PC + 4 + disp * 2,         disp 0 to 255
//
// The entry must be after the instruction and at most 1020 (mov.l) or 510
// (mov.w) bytes after it. The branches also have short ranges:
//
//   bt, bf     PC + 4 + disp * 2, disp -128 to 127
//   bra, bsr   PC + 4 + disp * 2, disp -2048 to 2047
//
// This pass:
//
//  1. Makes the conditional branches that are out of range into an
//     inverted conditional branch over a bra, and the bra instructions that
//     are out of range into a jmp through a register.
//  2. Puts the constant pool entries in pools in the code. A pool goes after
//     a block that does not fall through. If there is no such block in
//     range, the pass splits a block and adds a bra over the pool.
//  3. Does steps 1 and 2 again until the branches are in range. A pool
//     makes the code longer, so a branch can go out of range.
//
// The delay slot filler runs after this pass. It can only make the code
// shorter, so the ranges stay correct; the pass keeps a margin of 4 bytes
// for the changes of alignment that this can cause.
//
//===----------------------------------------------------------------------===//

#include "SuperH.h"
#include "SuperHConstantPoolValue.h"
#include "SuperHInstrInfo.h"
#include "SuperHSubtarget.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/SmallSet.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/CodeGen/LivePhysRegs.h"
#include "llvm/CodeGen/MachineConstantPool.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineInstrBundle.h"
#include "llvm/IR/Function.h"
#include "llvm/Support/Debug.h"

using namespace llvm;

#define DEBUG_TYPE "superh-cp-islands"

STATISTIC(NumPools, "Number of literal pools");
STATISTIC(NumEntries, "Number of literal pool entries");
STATISTIC(NumSplits, "Number of blocks split for a literal pool");
STATISTIC(NumCondRelaxed, "Number of conditional branches made longer");
STATISTIC(NumFarJumps, "Number of bra made into a jmp");

namespace {

/// The margin, in bytes, for the changes that the delay slot filler can make
/// to the alignment.
constexpr int64_t Margin = 4;

class SuperHConstantIslands : public MachineFunctionPass {
public:
  static char ID;
  SuperHConstantIslands() : MachineFunctionPass(ID) {}

  StringRef getPassName() const override {
    return "SuperH literal pools and long branches";
  }

  MachineFunctionProperties getRequiredProperties() const override {
    return MachineFunctionProperties().setNoVRegs();
  }

  bool runOnMachineFunction(MachineFunction &MF) override;

  /// A user of a constant pool entry.
  struct CPUser {
    MachineInstr *MI;
    unsigned CPI;         ///< The index in the MachineConstantPool.
    int64_t Deadline = 0; ///< The last address that the entry can have.
  };

private:
  MachineFunction *MF = nullptr;
  const SuperHInstrInfo *TII = nullptr;
  MachineConstantPool *MCP = nullptr;
  /// The original constant pool index of each user.
  DenseMap<MachineInstr *, unsigned> UserCPI;
  /// The blocks that hold pools.
  SmallVector<MachineBasicBlock *, 8> PoolBlocks;
  unsigned NextLabel = 0;

  std::vector<int64_t> BlockOffset;

  /// Compute the offset of each block.
  void computeOffsets();
  /// Return the offset of MI.
  int64_t getOffset(const MachineInstr &MI) const;

  /// Make the branches that are out of range longer. Return true if a
  /// branch changed.
  bool relaxBranches();
  /// Make an out-of-range bt or bf into an inverted branch over a bra.
  void relaxCondBranch(MachineInstr &MI);
  /// Make an out-of-range bra into a jmp through r0.
  void relaxUncondBranch(MachineInstr &MI);

  /// Remove the pools that an earlier iteration made.
  void removePools();
  /// Put the constant pool entries in pools.
  void placePools();
  /// Make a pool after block After for the users in Pending.
  void emitPool(MachineBasicBlock *After, std::vector<CPUser> &Pending);
  /// Return the size of a pool for the users in Pending, with the worst
  /// alignment padding.
  int64_t getPoolSize(const std::vector<CPUser> &Pending) const;
  /// Return true if the users of Pending accept a pool at Offset.
  bool poolFits(const std::vector<CPUser> &Pending, int64_t Offset) const;
  /// Return the offset of a pool that is put at the next place where the
  /// pass can split a block, if it does not split before I.
  int64_t nextSplitPool(MachineBasicBlock::iterator I, int64_t Offset) const;
};

} // namespace

char SuperHConstantIslands::ID = 0;

INITIALIZE_PASS(SuperHConstantIslands, DEBUG_TYPE,
                "SuperH literal pools and long branches", false, false)

/// Return true if MI loads from the constant pool.
static bool isCPUser(const MachineInstr &MI) {
  switch (MI.getOpcode()) {
  case SH::MOVL_PC:
  case SH::MOVW_PC:
  case SH::MOVA:
    return MI.getOperand(1).isCPI();
  default:
    return false;
  }
}

/// Return true if MBB can fall through to the next block.
static bool canFallThrough(const MachineBasicBlock &MBB) {
  if (MBB.empty())
    return true;
  const MachineInstr &Last = MBB.back();
  return !Last.isBarrier();
}

/// Return true if a pool can go after MBB. MBB must not fall through, and
/// no conditional branch of MBB can go to the next block: a pool there
/// moves the target of the short bt or bf (for example the skip branch of
/// a relaxed conditional branch) away.
static bool isPoolSpot(const MachineBasicBlock &MBB) {
  if (canFallThrough(MBB))
    return false;
  auto Next = std::next(MBB.getIterator());
  if (Next == MBB.getParent()->end())
    return true;
  for (const MachineInstr &T : MBB.terminators())
    if ((T.getOpcode() == SH::BT || T.getOpcode() == SH::BF) &&
        T.getOperand(0).getMBB() == &*Next)
      return false;
  return true;
}

/// Compute the offset of each block.
void SuperHConstantIslands::computeOffsets() {
  MF->RenumberBlocks();
  BlockOffset.assign(MF->getNumBlockIDs() + 1, 0);
  int64_t Offset = 0;
  for (MachineBasicBlock &MBB : *MF) {
    Offset = alignTo(Offset, MBB.getAlignment());
    BlockOffset[MBB.getNumber()] = Offset;
    for (const MachineInstr &MI : MBB)
      Offset += TII->getInstSizeInBytes(MI);
  }
  BlockOffset.back() = Offset;
}

/// Return the offset of MI.
int64_t SuperHConstantIslands::getOffset(const MachineInstr &MI) const {
  const MachineBasicBlock &MBB = *MI.getParent();
  int64_t Offset = BlockOffset[MBB.getNumber()];
  for (const MachineInstr &I : MBB) {
    if (&I == &MI)
      return Offset;
    Offset += TII->getInstSizeInBytes(I);
  }
  llvm_unreachable("instruction not in its block");
}

/// Return true if a branch at Offset can reach Target with a displacement
/// of Bits bits (times 2).
static bool isBranchInRange(int64_t Offset, int64_t Target, unsigned Bits) {
  int64_t Delta = Target - (Offset + 4);
  int64_t Max = ((int64_t(1) << (Bits - 1)) - 1) * 2 - Margin;
  int64_t Min = -(int64_t(1) << (Bits - 1)) * 2 + Margin;
  return Delta >= Min && Delta <= Max;
}

/// Make the out-of-range branches longer.
bool SuperHConstantIslands::relaxBranches() {
  bool Changed = false;
  bool Again = true;
  while (Again) {
    Again = false;
    computeOffsets();
    for (MachineBasicBlock &MBB : *MF) {
      for (MachineInstr &MI : MBB) {
        unsigned Opc = MI.getOpcode();
        if (Opc != SH::BT && Opc != SH::BF && Opc != SH::BRA)
          continue;
        MachineBasicBlock *Dest = MI.getOperand(0).getMBB();
        unsigned Bits = Opc == SH::BRA ? 12 : 8;
        if (isBranchInRange(getOffset(MI), BlockOffset[Dest->getNumber()],
                            Bits))
          continue;
        if (Opc == SH::BRA)
          relaxUncondBranch(MI);
        else
          relaxCondBranch(MI);
        Changed = Again = true;
        break;
      }
      if (Again)
        break;
    }
  }
  return Changed;
}

/// Make bt L into bf Next; bra L. If a bra M follows the bt, it goes into a
/// new block: bf NewBB; bra L; NewBB: bra M.
void SuperHConstantIslands::relaxCondBranch(MachineInstr &MI) {
  ++NumCondRelaxed;
  MachineBasicBlock *MBB = MI.getParent();
  MachineBasicBlock *Dest = MI.getOperand(0).getMBB();
  DebugLoc DL = MI.getDebugLoc();
  unsigned InvOpc = MI.getOpcode() == SH::BT ? SH::BF : SH::BT;

  MachineBasicBlock::iterator Next = std::next(MI.getIterator());
  MachineBasicBlock *Skip;
  if (Next != MBB->end() && Next->getOpcode() == SH::BRA) {
    // Move the bra into a new block after MBB.
    MachineBasicBlock *NewBB =
        MF->CreateMachineBasicBlock(MBB->getBasicBlock());
    MF->insert(std::next(MBB->getIterator()), NewBB);
    MachineBasicBlock *Other = Next->getOperand(0).getMBB();
    NewBB->splice(NewBB->end(), MBB, Next, MBB->end());
    NewBB->addSuccessor(Other);
    LivePhysRegs LiveRegs;
    computeAndAddLiveIns(LiveRegs, *NewBB);
    Skip = NewBB;
    if (Other != Dest)
      MBB->replaceSuccessor(Other, NewBB);
    else
      MBB->addSuccessor(NewBB);
  } else {
    // The fall-through block.
    Skip = &*std::next(MBB->getIterator());
  }
  BuildMI(*MBB, MBB->end(), DL, TII->get(InvOpc)).addMBB(Skip);
  BuildMI(*MBB, MBB->end(), DL, TII->get(SH::BRA)).addMBB(Dest);
  MI.eraseFromParent();
  if (!MBB->isSuccessor(Skip))
    MBB->addSuccessor(Skip);
}

/// Make bra L into a jmp through r0. r0 is saved on the stack, and the
/// delay slot gives it back:
///
///   mov.l r0,@-r15
///   mov.l .Lentry,r0    (the address of L)
///   jmp @r0
///   mov.l @r15+,r0      (in the delay slot)
void SuperHConstantIslands::relaxUncondBranch(MachineInstr &MI) {
  ++NumFarJumps;
  MachineBasicBlock *MBB = MI.getParent();
  MachineBasicBlock *Dest = MI.getOperand(0).getMBB();
  DebugLoc DL = MI.getDebugLoc();
  // The jump sequence has instructions that are not terminators. If a
  // conditional branch comes before the bra, move the bra into a new block
  // after MBB. The conditional branch then falls through to the new block.
  if (&*MBB->getFirstTerminator() != &MI) {
    MachineBasicBlock *NewBB =
        MF->CreateMachineBasicBlock(MBB->getBasicBlock());
    MF->insert(std::next(MBB->getIterator()), NewBB);
    NewBB->splice(NewBB->end(), MBB, MI.getIterator(), MBB->end());
    NewBB->addSuccessor(Dest);
    bool CondToDest = false;
    for (const MachineInstr &T : MBB->terminators())
      for (const MachineOperand &MO : T.operands())
        if (MO.isMBB() && MO.getMBB() == Dest)
          CondToDest = true;
    if (CondToDest)
      MBB->addSuccessor(NewBB);
    else
      MBB->replaceSuccessor(Dest, NewBB);
    LivePhysRegs LiveRegs;
    computeAndAddLiveIns(LiveRegs, *NewBB);
    MBB = NewBB;
  }
  Dest->setMachineBlockAddressTaken();
  auto *CPV = SuperHConstantPoolValue::createBlock(
      MF->getFunction().getContext(), Dest);
  unsigned CPI = MCP->getConstantPoolIndex(CPV, Align(4));

  MachineBasicBlock::iterator I = MI.getIterator();
  // r0 can be dead here: the save then stores an undefined value.
  BuildMI(*MBB, I, DL, TII->get(SH::MOVL_STM), SH::R15)
      .addReg(SH::R0, RegState::Undef)
      .addReg(SH::R15);
  BuildMI(*MBB, I, DL, TII->get(SH::MOVL_PC), SH::R0).addConstantPoolIndex(CPI);
  MachineInstr *Jmp =
      BuildMI(*MBB, I, DL, TII->get(SH::JMP)).addReg(SH::R0, RegState::Kill);
  MachineInstr *Pop = BuildMI(*MBB, I, DL, TII->get(SH::MOVL_LDP), SH::R0)
                          .addReg(SH::R15, RegState::Define)
                          .addReg(SH::R15);
  MI.eraseFromParent();
  MIBundleBuilder(*MBB, Jmp->getIterator(), std::next(Pop->getIterator()));
  finalizeBundle(*MBB, Jmp->getIterator(), std::next(Pop->getIterator()));
}

/// Remove the pools of an earlier iteration. The bra instructions over them
/// stay.
void SuperHConstantIslands::removePools() {
  for (MachineBasicBlock *MBB : PoolBlocks)
    MBB->eraseFromParent();
  PoolBlocks.clear();
  // Give the users their original indices.
  for (auto &[MI, CPI] : UserCPI)
    MI->getOperand(1).setIndex(CPI);
}

/// Return the size and the alignment of entry CPI.
static std::pair<unsigned, Align> getEntrySize(const MachineConstantPool &MCP,
                                               const DataLayout &DL,
                                               unsigned CPI) {
  const MachineConstantPoolEntry &E = MCP.getConstants()[CPI];
  unsigned Size = E.getSizeInBytes(DL);
  return {Size, E.getAlign()};
}

/// Return the constant pool indices of Pending that must be aligned to 4:
/// the entries with an alignment of 4 or more, and the entries of a user
/// other than mov.w. mova and mov.l need a 4-byte aligned address, also
/// for an entry with a smaller alignment (for example a string). Only the
/// 2-byte entries of mov.w can be at an address that is not aligned to 4.
static DenseSet<unsigned>
getWideEntries(const MachineConstantPool &MCP, const DataLayout &DL,
               ArrayRef<SuperHConstantIslands::CPUser> Pending) {
  DenseSet<unsigned> Wide;
  for (const auto &U : Pending)
    if (getEntrySize(MCP, DL, U.CPI).second.value() >= 4 ||
        U.MI->getOpcode() != SH::MOVW_PC)
      Wide.insert(U.CPI);
  return Wide;
}

/// Return the size of a pool for the users in Pending, with the worst
/// alignment padding.
int64_t
SuperHConstantIslands::getPoolSize(const std::vector<CPUser> &Pending) const {
  const DataLayout &DL = MF->getDataLayout();
  SmallSet<unsigned, 16> Seen;
  DenseSet<unsigned> Wide = getWideEntries(*MCP, DL, Pending);
  int64_t Size = 2;
  for (const CPUser &U : Pending) {
    if (!Seen.insert(U.CPI).second)
      continue;
    // A 4-byte aligned entry can need up to 3 bytes of padding after it.
    unsigned EntrySize = getEntrySize(*MCP, DL, U.CPI).first;
    Size += Wide.count(U.CPI) ? alignTo(EntrySize, 4) : EntrySize;
  }
  return Size;
}

/// Return true if each user of Pending accepts a pool that starts at
/// Offset. The 2-byte entries come first, because mov.w has the shorter
/// range. Then the 4-byte entries come, aligned to 4.
bool SuperHConstantIslands::poolFits(const std::vector<CPUser> &Pending,
                                     int64_t Offset) const {
  const DataLayout &DL = MF->getDataLayout();
  int64_t Addr = alignTo(Offset, 4);
  DenseMap<unsigned, int64_t> EntryAddr;
  DenseSet<unsigned> WideSet = getWideEntries(*MCP, DL, Pending);
  for (unsigned Pass = 0; Pass != 2; ++Pass) {
    for (const CPUser &U : Pending) {
      unsigned Size = getEntrySize(*MCP, DL, U.CPI).first;
      bool Wide = WideSet.count(U.CPI);
      if (Wide != (Pass == 1) || EntryAddr.count(U.CPI))
        continue;
      if (Wide)
        Addr = alignTo(Addr, 4);
      EntryAddr[U.CPI] = Addr;
      Addr += Size;
    }
  }
  for (const CPUser &U : Pending)
    if (EntryAddr[U.CPI] > U.Deadline)
      return false;
  return true;
}

/// Return the offset of a pool that is put at the next place where the
/// pass can split a block, if it does not split before I. I is at Offset.
/// The pass splits only before an instruction that is not the first of
/// its block. Thus, when I is the last instruction of its block, the next
/// place is after the first instruction of a later block.
int64_t
SuperHConstantIslands::nextSplitPool(MachineBasicBlock::iterator I,
                                     int64_t Offset) const {
  MachineBasicBlock *MBB = I->getParent();
  int64_t O = Offset + TII->getInstSizeInBytes(*I);
  if (std::next(I) == MBB->end()) {
    for (auto NI = std::next(MBB->getIterator()); NI != MF->end(); ++NI) {
      O = alignTo(O, NI->getAlignment());
      if (NI->empty())
        continue;
      O += TII->getInstSizeInBytes(NI->front());
      if (std::next(NI->begin()) != NI->end())
        break;
    }
  }
  // The bra and its delay slot nop before the pool.
  return O + 4;
}

/// Make a pool after block After for the users in Pending. The users get
/// the labels of their entries.
void SuperHConstantIslands::emitPool(MachineBasicBlock *After,
                                     std::vector<CPUser> &Pending) {
  ++NumPools;
  const DataLayout &DL = MF->getDataLayout();
  MachineBasicBlock *Pool = MF->CreateMachineBasicBlock();
  MF->insert(std::next(After->getIterator()), Pool);
  PoolBlocks.push_back(Pool);
  Pool->setAlignment(Align(4));
  DenseMap<unsigned, unsigned> Label;
  // The 2-byte entries first (see poolFits). The size operand of an entry
  // includes the padding before it.
  int64_t Addr = 0;
  DenseSet<unsigned> WideSet = getWideEntries(*MCP, DL, Pending);
  for (unsigned Pass = 0; Pass != 2; ++Pass) {
    for (CPUser &U : Pending) {
      unsigned Size = getEntrySize(*MCP, DL, U.CPI).first;
      bool Wide = WideSet.count(U.CPI);
      if (Wide != (Pass == 1))
        continue;
      auto It = Label.find(U.CPI);
      if (It == Label.end()) {
        ++NumEntries;
        unsigned Id = NextLabel++;
        It = Label.insert({U.CPI, Id}).first;
        int64_t Pad = Wide ? alignTo(Addr, 4) - Addr : 0;
        Addr += Pad + Size;
        BuildMI(Pool, DebugLoc(), TII->get(SH::CONSTPOOL_ENTRY))
            .addImm(Id)
            .addConstantPoolIndex(U.CPI)
            .addImm(Pad + Size);
      }
      U.MI->getOperand(1).setIndex(It->second);
    }
  }
  Pending.clear();
}

/// Put the constant pool entries in pools. The pass walks the code in
/// order and keeps the users that do not have an entry yet. At the end of
/// a block that does not fall through, it makes a pool if the users could
/// not wait for the next such block. If no such block is in range, it
/// splits the block and adds a bra over the pool.
void SuperHConstantIslands::placePools() {
  computeOffsets();
  const DataLayout &DL = MF->getDataLayout();
  std::vector<CPUser> Pending;
  int64_t Offset = 0;

  // The deadline of a user at offset O.
  auto Deadline = [&](const MachineInstr &MI, int64_t O) -> int64_t {
    if (MI.getOpcode() == SH::MOVW_PC)
      return O + 4 + 510 - Margin;
    return (O & ~int64_t(3)) + 4 + 1020 - Margin;
  };

  // The blocks in order; the pass adds blocks as it goes.
  for (MachineFunction::iterator BI = MF->begin(); BI != MF->end(); ++BI) {
    MachineBasicBlock *MBB = &*BI;
    Offset = alignTo(Offset, MBB->getAlignment());
    for (MachineBasicBlock::iterator I = MBB->begin(); I != MBB->end(); ++I) {
      MachineInstr &MI = *I;
      int64_t Size = TII->getInstSizeInBytes(MI);
      // Split before MI if the pool cannot wait for the next place to
      // split: a bra and its nop (4 bytes), then the pool.
      if (!Pending.empty() && I != MBB->begin() &&
          !poolFits(Pending, nextSplitPool(I, Offset))) {
        ++NumSplits;
        MachineBasicBlock *Rest =
            MF->CreateMachineBasicBlock(MBB->getBasicBlock());
        MF->insert(std::next(MBB->getIterator()), Rest);
        Rest->splice(Rest->end(), MBB, I, MBB->end());
        Rest->transferSuccessorsAndUpdatePHIs(MBB);
        MBB->addSuccessor(Rest);
        LivePhysRegs LiveRegs;
        computeAndAddLiveIns(LiveRegs, *Rest);
        BuildMI(MBB, DebugLoc(), TII->get(SH::BRA)).addMBB(Rest);
        Offset += 4;
        if (!poolFits(Pending, Offset))
          report_fatal_error("SuperH literal pool out of range");
        emitPool(MBB, Pending);
        Offset = alignTo(Offset, 4) + 0; // the pool block offset
        // Account for the pool: walk its entries.
        MachineBasicBlock *Pool = &*std::next(MBB->getIterator());
        for (const MachineInstr &E : *Pool)
          Offset += E.getOperand(2).getImm();
        // Continue with Rest: the loop moves BI to the pool block, then
        // to Rest.
        BI = Pool->getIterator();
        goto NextBlock;
      }
      if (isCPUser(MI)) {
        unsigned CPI = MI.getOperand(1).getIndex();
        UserCPI.try_emplace(&MI, CPI);
        Pending.push_back({&MI, CPI, Deadline(MI, Offset)});
      }
      Offset += Size;
    }

    // At a block that does not fall through, make the pool now if it
    // cannot wait for the next such block.
    if (!Pending.empty() && isPoolSpot(*MBB)) {
      // Find the end of the next block that does not fall through, and the
      // users before it.
      int64_t NextEnd = Offset;
      std::vector<CPUser> Later = Pending;
      bool Found = false;
      for (auto NI = std::next(MBB->getIterator()); NI != MF->end(); ++NI) {
        NextEnd = alignTo(NextEnd, NI->getAlignment());
        for (MachineInstr &MI : *NI) {
          if (isCPUser(MI))
            Later.push_back(
                {&MI, unsigned(MI.getOperand(1).getIndex()), INT64_MAX});
          NextEnd += TII->getInstSizeInBytes(MI);
        }
        if (isPoolSpot(*NI)) {
          Found = true;
          break;
        }
      }
      // Wait if the pool, with the later users, fits after the next block.
      bool Wait = Found && poolFits(Later, NextEnd) &&
                  getPoolSize(Later) + NextEnd <
                      std::min_element(
                          Pending.begin(), Pending.end(),
                          [](const CPUser &A, const CPUser &B) {
                            return A.Deadline < B.Deadline;
                          })
                          ->Deadline;
      if (!Wait) {
        emitPool(MBB, Pending);
        MachineBasicBlock *Pool = &*std::next(MBB->getIterator());
        Offset = alignTo(Offset, 4);
        for (const MachineInstr &E : *Pool)
          Offset += E.getOperand(2).getImm();
        BI = Pool->getIterator();
      }
    }
  NextBlock:;
  }
  if (!Pending.empty()) {
    // The last block falls through (it ends with an unreachable or a call
    // that does not return): put the pool at the end.
    MachineBasicBlock *Last = &MF->back();
    if (!poolFits(Pending, Offset))
      report_fatal_error("SuperH literal pool out of range");
    emitPool(Last, Pending);
  }
  (void)DL;
}

/// Run the pass.
bool SuperHConstantIslands::runOnMachineFunction(MachineFunction &Fn) {
  MF = &Fn;
  // SHmedia code has no PC-relative constant loads (movi and shori make
  // the constants) and no short branches.
  if (MF->getSubtarget<SuperHSubtarget>().inSHmedia())
    return false;
  TII = MF->getSubtarget<SuperHSubtarget>().getInstrInfo();
  MCP = MF->getConstantPool();
  UserCPI.clear();
  PoolBlocks.clear();
  NextLabel = 0;

  // The PC-relative loads need a known alignment of the code.
  MF->ensureAlignment(Align(4));

  bool Changed = false;
  for (unsigned Iter = 0;; ++Iter) {
    if (Iter > 30)
      report_fatal_error("SuperH literal pool placement does not converge");
    Changed |= relaxBranches();
    if (!MCP->isEmpty()) {
      removePools();
      placePools();
      Changed = true;
    }
    computeOffsets();
    // Check the branches again: the pools make the code longer.
    bool AllInRange = true;
    for (MachineBasicBlock &MBB : *MF)
      for (MachineInstr &MI : MBB) {
        unsigned Opc = MI.getOpcode();
        if (Opc != SH::BT && Opc != SH::BF && Opc != SH::BRA)
          continue;
        MachineBasicBlock *Dest = MI.getOperand(0).getMBB();
        if (!isBranchInRange(getOffset(MI), BlockOffset[Dest->getNumber()],
                             Opc == SH::BRA ? 12 : 8))
          AllInRange = false;
      }
    if (AllInRange)
      break;
  }
  return Changed;
}

/// Make the constant island pass.
FunctionPass *llvm::createSuperHConstantIslandPass() {
  return new SuperHConstantIslands();
}
