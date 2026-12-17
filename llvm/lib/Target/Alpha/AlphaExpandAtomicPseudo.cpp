//===-- AlphaExpandAtomicPseudo.cpp - Expand the atomic pseudos -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This pass expands the compare-and-swap pseudos (CMPXCHG32, CMPXCHG64)
// into load-locked and store-conditional loops. It runs after register
// allocation, so that no spill or reload can go between LDx_L and STx_C:
// a store between them can clear the lock flag.
//
//   loop:  ldx_l  dst, 0(ptr)
//          cmpeq  dst, cmp, at
//          beq    at, done
//   store: bis    new, new, at
//          stx_c  at, 0(ptr)
//          beq    at, loop
//   done:
//
//===----------------------------------------------------------------------===//

#include "Alpha.h"
#include "AlphaInstrInfo.h"
#include "AlphaSubtarget.h"
#include "llvm/CodeGen/LivePhysRegs.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"

using namespace llvm;

#define DEBUG_TYPE "alpha-expand-atomic"
#define PASS_NAME "Alpha atomic pseudo instruction expansion"

namespace {

class AlphaExpandAtomicPseudo : public MachineFunctionPass {
public:
  static char ID;

  /// Makes the pass.
  AlphaExpandAtomicPseudo() : MachineFunctionPass(ID) {}

  /// Expands each compare-and-swap pseudo of \p MF.
  bool runOnMachineFunction(MachineFunction &MF) override;

  /// Returns the name of the pass.
  StringRef getPassName() const override { return PASS_NAME; }

private:
  /// Expands the pseudo \p MI into a loop. Returns the block that holds
  /// the instructions after the pseudo.
  MachineBasicBlock *expandCmpSwap(MachineInstr &MI, bool Is64);
};

} // namespace

char AlphaExpandAtomicPseudo::ID = 0;

INITIALIZE_PASS(AlphaExpandAtomicPseudo, DEBUG_TYPE, PASS_NAME, false, false)

bool AlphaExpandAtomicPseudo::runOnMachineFunction(MachineFunction &MF) {
  bool Changed = false;
  for (auto MBBI = MF.begin(); MBBI != MF.end(); ++MBBI) {
    for (auto I = MBBI->begin(); I != MBBI->end();) {
      MachineInstr &MI = *I++;
      unsigned Opc = MI.getOpcode();
      if (Opc != Alpha::CMPXCHG32 && Opc != Alpha::CMPXCHG64)
        continue;
      MachineBasicBlock *Done = expandCmpSwap(MI, Opc == Alpha::CMPXCHG64);
      // Continue in the block after the loop.
      MBBI = Done->getIterator();
      I = Done->begin();
      Changed = true;
    }
  }
  return Changed;
}

MachineBasicBlock *AlphaExpandAtomicPseudo::expandCmpSwap(MachineInstr &MI,
                                                          bool Is64) {
  MachineBasicBlock &MBB = *MI.getParent();
  MachineFunction &MF = *MBB.getParent();
  const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
  DebugLoc DL = MI.getDebugLoc();
  Register Dst = MI.getOperand(0).getReg();
  Register Ptr = MI.getOperand(1).getReg();
  Register Cmp = MI.getOperand(2).getReg();
  Register New = MI.getOperand(3).getReg();

  const BasicBlock *BB = MBB.getBasicBlock();
  MachineBasicBlock *Loop = MF.CreateMachineBasicBlock(BB);
  MachineBasicBlock *Store = MF.CreateMachineBasicBlock(BB);
  MachineBasicBlock *Done = MF.CreateMachineBasicBlock(BB);
  MachineFunction::iterator InsertPt = std::next(MBB.getIterator());
  MF.insert(InsertPt, Loop);
  MF.insert(InsertPt, Store);
  MF.insert(InsertPt, Done);

  // The instructions after the pseudo go to Done.
  Done->splice(Done->end(), &MBB, std::next(MI.getIterator()), MBB.end());
  Done->transferSuccessorsAndUpdatePHIs(&MBB);
  MBB.addSuccessor(Loop);
  Loop->addSuccessor(Store);
  Loop->addSuccessor(Done);
  Store->addSuccessor(Loop);
  Store->addSuccessor(Done);

  BuildMI(Loop, DL, TII.get(Is64 ? Alpha::LDQ_L : Alpha::LDL_L), Dst)
      .addImm(0)
      .addReg(Ptr);
  BuildMI(Loop, DL, TII.get(Alpha::CMPEQr), Alpha::R28)
      .addReg(Dst)
      .addReg(Cmp);
  BuildMI(Loop, DL, TII.get(Alpha::BEQ)).addReg(Alpha::R28).addMBB(Done);

  BuildMI(Store, DL, TII.get(Alpha::BISr), Alpha::R28)
      .addReg(New)
      .addReg(New);
  BuildMI(Store, DL, TII.get(Is64 ? Alpha::STQ_C : Alpha::STL_C), Alpha::R28)
      .addReg(Alpha::R28)
      .addImm(0)
      .addReg(Ptr);
  BuildMI(Store, DL, TII.get(Alpha::BEQ)).addReg(Alpha::R28).addMBB(Loop);

  MI.eraseFromParent();

  // Compute the live-in registers of the new blocks. The loop is a cycle,
  // so this repeats until nothing changes.
  fullyRecomputeLiveIns({Done, Store, Loop});
  return Done;
}

/// Makes the pass that expands the compare-and-swap pseudos.
FunctionPass *llvm::createAlphaExpandAtomicPseudoPass() {
  return new AlphaExpandAtomicPseudo();
}
