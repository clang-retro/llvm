//===-- SuperHFPSCRMode.cpp - Set FPSCR.PR for the FPU instructions -------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The SH-4 FPU has one encoding for the single-precision and the double-
// precision arithmetic. FPSCR.PR selects the precision at run time. This
// pass adds a change of FPSCR.PR before each floating-point instruction
// that needs the other precision.
//
// The ABI value of PR (1 for -m4, 0 for -m4-single) is in effect at the
// function entry, before each call and before each return.
//
// The pass gives each block boundary a mode. The boundaries that an edge
// joins (the exit of a block and the entry of its successor) must have the
// same mode, and a block without floating-point instructions or calls joins
// its entry and its exit. A union-find puts the boundaries in groups. Each
// group takes the mode that the instructions next to it need most, weighted
// by the loop depth. Thus a loop of single-precision code changes the mode
// before the loop and after it, not in each iteration.
//
// Inside a block, the pass changes the mode before an instruction that needs
// the other mode, and at the end of the block if the exit mode is different.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/SuperHBaseInfo.h"
#include "SuperH.h"
#include "SuperHInstrInfo.h"
#include "SuperHSubtarget.h"
#include "llvm/ADT/IntEqClasses.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineLoopInfo.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"

using namespace llvm;

#define DEBUG_TYPE "superh-fpscr-mode"

namespace {

/// The precision that an instruction needs: -1 for none, 0 for single, 1
/// for double.
using Mode = int;
constexpr Mode NoMode = -1;

class SuperHFPSCRMode : public MachineFunctionPass {
public:
  static char ID;
  SuperHFPSCRMode() : MachineFunctionPass(ID) {}

  StringRef getPassName() const override { return "SuperH FPSCR.PR modes"; }

  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.addRequired<MachineLoopInfoWrapperPass>();
    AU.addPreserved<MachineLoopInfoWrapperPass>();
    AU.setPreservesCFG();
    MachineFunctionPass::getAnalysisUsage(AU);
  }

  bool runOnMachineFunction(MachineFunction &MF) override;

private:
  const SuperHInstrInfo *TII = nullptr;
  const SuperHSubtarget *STI = nullptr;
  Mode ABIMode = 0;

  /// Return the mode that MI needs.
  Mode getNeed(const MachineInstr &MI) const;
  /// Insert a change of PR before I.
  void insertToggle(MachineBasicBlock &MBB, MachineBasicBlock::iterator I);
};

} // namespace

char SuperHFPSCRMode::ID = 0;

INITIALIZE_PASS(SuperHFPSCRMode, DEBUG_TYPE, "SuperH FPSCR.PR modes", false,
                false)

/// Return the mode that MI needs. A call, a return and inline assembly
/// need the ABI mode.
Mode SuperHFPSCRMode::getNeed(const MachineInstr &MI) const {
  if (MI.isCall() || MI.isReturn() || MI.isInlineAsm())
    return ABIMode;
  switch (SHII::getPrecision(MI.getDesc())) {
  case SHII::PrecSingle:
    return 0;
  case SHII::PrecDouble:
    return 1;
  default:
    return NoMode;
  }
}

/// Insert a change of PR before I.
void SuperHFPSCRMode::insertToggle(MachineBasicBlock &MBB,
                                   MachineBasicBlock::iterator I) {
  DebugLoc DL = I != MBB.end() ? I->getDebugLoc() : DebugLoc();
  if (STI->hasSH4A()) {
    BuildMI(MBB, I, DL, TII->get(SH::FPCHG));
    return;
  }
  MachineRegisterInfo &MRI = MBB.getParent()->getRegInfo();
  Register T1 = MRI.createVirtualRegister(&SH::GPRRegClass);
  Register T2 = MRI.createVirtualRegister(&SH::GPRRegClass);
  BuildMI(MBB, I, DL, TII->get(SH::FPSCR_TOGGLE_PR))
      .addReg(T1, RegState::Define | RegState::Dead)
      .addReg(T2, RegState::Define | RegState::Dead);
}

/// Set the modes of the function.
bool SuperHFPSCRMode::runOnMachineFunction(MachineFunction &MF) {
  STI = &MF.getSubtarget<SuperHSubtarget>();
  // SHmedia has separate single and double instructions.
  if (!STI->needsPRSwitch() || STI->inSHmedia())
    return false;
  TII = STI->getInstrInfo();
  ABIMode = STI->getABIPrecisionDouble() ? 1 : 0;

  // Find the first and the last need of each block.
  unsigned NumBlocks = MF.getNumBlockIDs();
  SmallVector<Mode, 32> First(NumBlocks, NoMode), Last(NumBlocks, NoMode);
  bool AnyFP = false;
  for (MachineBasicBlock &MBB : MF) {
    for (MachineInstr &MI : MBB) {
      Mode M = getNeed(MI);
      if (M == NoMode)
        continue;
      if (!MI.isCall() && !MI.isReturn() && !MI.isInlineAsm())
        AnyFP = true;
      if (First[MBB.getNumber()] == NoMode)
        First[MBB.getNumber()] = M;
      // After a call, the mode is the ABI mode.
      Last[MBB.getNumber()] = M;
    }
  }
  if (!AnyFP)
    return false;

  // Point 2 * N is the entry of block N, point 2 * N + 1 its exit.
  IntEqClasses Groups(2 * NumBlocks);
  for (MachineBasicBlock &MBB : MF) {
    unsigned N = MBB.getNumber();
    if (First[N] == NoMode)
      Groups.join(2 * N, 2 * N + 1);
    for (MachineBasicBlock *Succ : MBB.successors())
      Groups.join(2 * N + 1, 2 * Succ->getNumber());
  }
  Groups.compress();

  // Vote. The function entry and the landing pads must be in the ABI mode.
  MachineLoopInfo &MLI = getAnalysis<MachineLoopInfoWrapperPass>().getLI();
  SmallVector<std::array<uint64_t, 2>, 32> Votes(Groups.getNumClasses(),
                                                 {0, 0});
  SmallVector<bool, 32> Forced(Groups.getNumClasses(), false);
  for (MachineBasicBlock &MBB : MF) {
    unsigned N = MBB.getNumber();
    uint64_t W = uint64_t(1) << std::min(3 * MLI.getLoopDepth(&MBB), 48u);
    if (First[N] != NoMode)
      Votes[Groups[2 * N]][First[N]] += W;
    if (Last[N] != NoMode)
      Votes[Groups[2 * N + 1]][Last[N]] += W;
    if (&MBB == &MF.front() || MBB.isEHPad())
      Forced[Groups[2 * N]] = true;
  }
  auto GroupMode = [&](unsigned Point) -> Mode {
    unsigned G = Groups[Point];
    if (Forced[G])
      return ABIMode;
    return Votes[G][1] > Votes[G][0]   ? 1
           : Votes[G][0] > Votes[G][1] ? 0
                                       : ABIMode;
  };

  // Insert the changes.
  bool Changed = false;
  for (MachineBasicBlock &MBB : MF) {
    unsigned N = MBB.getNumber();
    Mode Cur = GroupMode(2 * N);
    for (MachineBasicBlock::iterator I = MBB.begin(), E = MBB.end(); I != E;
         ++I) {
      if (I->isTerminator() && !I->isReturn())
        break;
      Mode M = getNeed(*I);
      if (M == NoMode)
        continue;
      if (M != Cur) {
        insertToggle(MBB, I);
        Changed = true;
      }
      Cur = M;
    }
    // The exit mode, before the terminators. Nothing follows a return.
    if (MBB.succ_empty())
      continue;
    Mode Exit = GroupMode(2 * N + 1);
    if (Cur != Exit) {
      insertToggle(MBB, MBB.getFirstTerminator());
      Changed = true;
    }
  }
  return Changed;
}

/// Make the FPSCR mode pass.
FunctionPass *llvm::createSuperHFPSCRModePass() {
  return new SuperHFPSCRMode();
}
