//===-- SuperHTargetLoads.cpp - Move SHmedia "pt" out of loops ------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// An SHmedia branch goes through a target register. The branch pseudos
// (SM_BR, SM_BCC, SM_BCCI) become two instructions when they are printed:
// "pt label,tr0" and the branch through tr0. In a loop, the "pt" runs on
// each iteration, but its value does not change.
//
// This pass runs last, after the block layout. For each loop that has one
// predecessor block (the "preheader" below) and no call, it gives each branch
// target of the loop its own free caller-saved target register (tr1 to tr4). It
// puts the "pt" in the preheader and changes the branch pseudo to the real
// branch through that register:
//
//   preheader:  pt .LBB0_2,tr1
//   loop:       ...
//               bnei r3,0,tr1        (was: pt .LBB0_2,tr0; bnei r3,0,tr0)
//
// GCC does the same ("branch target load optimization"). The pass works on
// inner loops first. An outer loop then sees the registers that its inner
// loops use and does not use them. It also moves the loads of its inner
// loops before it, because they do not change in the outer loop.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/SuperHBaseInfo.h"
#include "SuperH.h"
#include "SuperHInstrInfo.h"
#include "SuperHSubtarget.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/CodeGen/MachineDominators.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineLoopInfo.h"

using namespace llvm;

#define DEBUG_TYPE "superh-target-loads"

STATISTIC(NumHoisted, "Number of SHmedia pt instructions moved out of loops");

namespace {

/// Moves the branch target loads of SHmedia loops to the preheaders.
class SuperHTargetLoads : public MachineFunctionPass {
public:
  static char ID;

  /// Makes the pass.
  SuperHTargetLoads() : MachineFunctionPass(ID) {}

  /// Returns the name of the pass.
  StringRef getPassName() const override {
    return "SuperH SHmedia branch target loads";
  }

  /// Moves the loads of each loop of an SHmedia function.
  bool runOnMachineFunction(MachineFunction &MF) override;

  /// Tells that the blocks do not change.
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.setPreservesCFG();
    MachineFunctionPass::getAnalysisUsage(AU);
  }

private:
  const SuperHInstrInfo *TII = nullptr;

  /// The target registers that are free in the function: tr1 to tr4,
  /// without the registers that inline assembly uses.
  SmallVector<MCRegister, 4> FreeTRs;

  /// Moves the loads of the loop L. Returns true if it changed L.
  bool hoistLoop(MachineLoop &L);

  /// Returns the target block of a branch pseudo, or nullptr if MI is not
  /// a branch pseudo to a block.
  static MachineBasicBlock *getTarget(const MachineInstr &MI);

  /// Replaces the branch pseudo MI with the real branch through TR.
  void rewriteBranch(MachineInstr &MI, MCRegister TR) const;
};

} // end anonymous namespace

char SuperHTargetLoads::ID = 0;

INITIALIZE_PASS(SuperHTargetLoads, DEBUG_TYPE,
                "SuperH SHmedia branch target loads", false, false)

/// Makes the pass that moves the SHmedia branch target loads out of loops.
FunctionPass *llvm::createSuperHTargetLoadsPass() {
  return new SuperHTargetLoads();
}

MachineBasicBlock *SuperHTargetLoads::getTarget(const MachineInstr &MI) {
  switch (MI.getOpcode()) {
  case SH::SM_BR:
    return MI.getOperand(0).getMBB();
  case SH::SM_BCC:
  case SH::SM_BCCI:
    return MI.getOperand(3).getMBB();
  default:
    return nullptr;
  }
}

void SuperHTargetLoads::rewriteBranch(MachineInstr &MI, MCRegister TR) const {
  MachineBasicBlock &MBB = *MI.getParent();
  const DebugLoc &DL = MI.getDebugLoc();
  if (MI.getOpcode() == SH::SM_BR) {
    // blink trN,r63: an unconditional branch that discards the return
    // address.
    BuildMI(MBB, MI, DL, TII->get(SH::SM_BRT)).addReg(TR).add(MI.getOperand(0));
  } else {
    unsigned Opc = SuperHInstrInfo::getSMBranchOpcode(
        MI.getOperand(0).getImm(), MI.getOpcode() == SH::SM_BCCI);
    BuildMI(MBB, MI, DL, TII->get(Opc))
        .add(MI.getOperand(1))
        .add(MI.getOperand(2))
        .addReg(TR);
  }
  MI.eraseFromParent();
}

bool SuperHTargetLoads::hoistLoop(MachineLoop &L) {
  // The loads go in the one block outside the loop that branches to the
  // header. It can have other successors: then the load runs also when the
  // loop does not, which costs one instruction.
  MachineBasicBlock *Preheader = L.getLoopPredecessor();
  if (!Preheader)
    return false;

  // Find the branch pseudos, the loads that this pass put before the inner
  // loops, and the target registers that the loop uses already. A call can
  // change tr1 to tr4, so a loop with a call keeps its loads.
  SmallVector<MachineInstr *, 8> Branches;
  SmallVector<MachineInstr *, 4> InnerLoads;
  SmallVector<MCRegister, 8> Used, Defined;
  for (MachineBasicBlock *MBB : L.blocks())
    for (MachineInstr &MI : *MBB) {
      if (MI.isCall())
        return false;
      if (getTarget(MI))
        Branches.push_back(&MI);
      if (MI.getOpcode() == SH::SM_PT)
        InnerLoads.push_back(&MI);
      for (const MachineOperand &MO : MI.operands())
        if (MO.isReg() && SH::TRCRegClass.contains(MO.getReg())) {
          Used.push_back(MO.getReg().asMCReg());
          if (MO.isDef())
            Defined.push_back(MO.getReg().asMCReg());
        }
    }

  MachineBasicBlock::iterator InsertPt = Preheader->getFirstTerminator();
  SmallVector<MCRegister, 4> LiveTRs;

  // The load of an inner loop does not change in this loop. If no other
  // instruction of this loop sets its register, it also goes before this
  // loop.
  for (MachineInstr *MI : InnerLoads) {
    MCRegister TR = MI->getOperand(0).getReg().asMCReg();
    if (count(Defined, TR) != 1)
      continue;
    Preheader->splice(InsertPt, MI->getParent(), MI);
    LiveTRs.push_back(TR);
  }

  // Give each target block a free register, while there are free ones.
  SmallVector<std::pair<MachineBasicBlock *, MCRegister>, 4> TRs;
  SmallVector<MCRegister, 4> Pool;
  for (MCRegister TR : FreeTRs)
    if (!is_contained(Used, TR))
      Pool.push_back(TR);
  for (MachineInstr *MI : Branches) {
    MachineBasicBlock *Target = getTarget(*MI);
    auto It = find_if(TRs, [&](auto &P) { return P.first == Target; });
    if (It == TRs.end()) {
      if (Pool.empty())
        continue;
      It = TRs.insert(TRs.end(), {Target, Pool.pop_back_val()});
      LiveTRs.push_back(It->second);
      // The "pt" uses the block label, which the printer must then write.
      Target->setLabelMustBeEmitted();
      BuildMI(*Preheader, InsertPt, MI->getDebugLoc(), TII->get(SH::SM_PT),
              It->second)
          .addMBB(Target);
    }
    rewriteBranch(*MI, It->second);
    ++NumHoisted;
  }

  // Each loaded register is live in all the blocks of the loop.
  for (MCRegister TR : LiveTRs)
    for (MachineBasicBlock *MBB : L.blocks())
      if (!MBB->isLiveIn(TR))
        MBB->addLiveIn(TR);
  return !LiveTRs.empty();
}

bool SuperHTargetLoads::runOnMachineFunction(MachineFunction &MF) {
  const auto &STI = MF.getSubtarget<SuperHSubtarget>();
  if (!STI.inSHmedia() || skipFunction(MF.getFunction()))
    return false;
  TII = STI.getInstrInfo();

  // Inline assembly can name a target register. Do not use the registers
  // that it names anywhere in the function.
  SmallVector<MCRegister, 4> Named;
  for (const MachineBasicBlock &MBB : MF)
    for (const MachineInstr &MI : MBB)
      if (MI.isInlineAsm())
        for (const MachineOperand &MO : MI.operands())
          if (MO.isReg() && SH::TRCRegClass.contains(MO.getReg()))
            Named.push_back(MO.getReg().asMCReg());
  FreeTRs.clear();
  for (MCRegister TR : {SH::TR4, SH::TR3, SH::TR2, SH::TR1})
    if (!is_contained(Named, TR))
      FreeTRs.push_back(TR);

  // Inner loops first: in the reverse of the preorder, each loop comes
  // after all its inner loops.
  // The passes after the layout change blocks and do not keep the loop
  // information, so the pass finds the loops again.
  bool Changed = false;
  MachineDominatorTree MDT(MF);
  MachineLoopInfo MLI(MDT);
  SmallVector<MachineLoop *, 8> Loops = MLI.getLoopsInPreorder();
  for (MachineLoop *L : reverse(Loops))
    Changed |= hoistLoop(*L);
  return Changed;
}
