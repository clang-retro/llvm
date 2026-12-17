//===-- IA64BranchHints.cpp - Branch prediction hints --------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Each IA-64 branch has a hint for the branch predictor: static taken
// (.sptk), static not taken (.spnt), dynamic taken (.dptk) or dynamic not
// taken (.dpnt). A static hint tells the processor to use the hint; a
// dynamic hint tells it to use the branch history and to start with the
// hint.
//
// The selector makes all conditional branches .sptk. This pass runs last,
// after block placement, and gives each conditional branch the hint of the
// probability that it is taken. The limits are those of GCC for IA-64:
//
//   probability < 2%   .spnt
//   probability < 50%  .dpnt
//   probability < 98%  .dptk
//   else               .sptk
//
// The probabilities come from profile data when there is some, else from
// the static heuristics of LLVM (__builtin_expect, loop back edges, calls to
// cold functions, and others).
//
//===----------------------------------------------------------------------===//

#include "IA64.h"
#include "IA64InstrInfo.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/CodeGen/MachineBranchProbabilityInfo.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"
#include "llvm/InitializePasses.h"
#include "llvm/Support/CommandLine.h"

using namespace llvm;

#define DEBUG_TYPE "ia64-branch-hints"

STATISTIC(NumSpnt, "Number of branches with the hint .spnt");
STATISTIC(NumDpnt, "Number of branches with the hint .dpnt");
STATISTIC(NumDptk, "Number of branches with the hint .dptk");

static cl::opt<bool>
    EnableBranchHints("ia64-branch-hints", cl::Hidden, cl::init(true),
                      cl::desc("Give IA-64 branches the hints of their "
                               "probabilities (else all are .sptk)"));

namespace {
/// Give each conditional branch the hint of its probability.
class IA64BranchHints : public MachineFunctionPass {
public:
  static char ID;
  IA64BranchHints() : MachineFunctionPass(ID) {
    initializeIA64BranchHintsPass(*PassRegistry::getPassRegistry());
  }

  /// Return the name of the pass.
  StringRef getPassName() const override { return "IA64 branch hints"; }

  /// Ask for the branch probabilities, and keep everything else.
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.addRequired<MachineBranchProbabilityInfoWrapperPass>();
    AU.setPreservesAll();
    MachineFunctionPass::getAnalysisUsage(AU);
  }

  /// Set the hints of the branches of \p MF. Return true on a change.
  bool runOnMachineFunction(MachineFunction &MF) override;
};
} // end anonymous namespace

char IA64BranchHints::ID = 0;

INITIALIZE_PASS_BEGIN(IA64BranchHints, DEBUG_TYPE, "IA64 branch hints", false,
                      false)
INITIALIZE_PASS_DEPENDENCY(MachineBranchProbabilityInfoWrapperPass)
INITIALIZE_PASS_END(IA64BranchHints, DEBUG_TYPE, "IA64 branch hints", false,
                    false)

/// Return the opcode of a conditional branch that is taken with probability
/// \p P.
static unsigned hintedOpcode(BranchProbability P) {
  if (P < BranchProbability(2, 100)) {
    ++NumSpnt;
    return IA64::BRCOND_NOTCALL_SPNT;
  }
  if (P < BranchProbability(50, 100)) {
    ++NumDpnt;
    return IA64::BRCOND_NOTCALL_DPNT;
  }
  if (P < BranchProbability(98, 100)) {
    ++NumDptk;
    return IA64::BRCOND_NOTCALL_DPTK;
  }
  return IA64::BRCOND_NOTCALL;
}

/// Replace each BRCOND_NOTCALL with the opcode of its hint.
bool IA64BranchHints::runOnMachineFunction(MachineFunction &MF) {
  if (!EnableBranchHints || skipFunction(MF.getFunction()))
    return false;
  const MachineBranchProbabilityInfo &MBPI =
      getAnalysis<MachineBranchProbabilityInfoWrapperPass>().getMBPI();
  const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
  bool Changed = false;
  for (MachineBasicBlock &MBB : MF) {
    for (MachineInstr &MI : MBB.terminators()) {
      if (MI.getOpcode() != IA64::BRCOND_NOTCALL || !MI.getOperand(1).isMBB())
        continue;
      MachineBasicBlock *Target = MI.getOperand(1).getMBB();
      if (!MBB.isSuccessor(Target))
        continue;
      unsigned Opc = hintedOpcode(MBPI.getEdgeProbability(&MBB, Target));
      if (Opc == MI.getOpcode())
        continue;
      MI.setDesc(TII.get(Opc));
      Changed = true;
    }
  }
  return Changed;
}

/// Make the pass that sets the branch hints.
FunctionPass *llvm::createIA64BranchHintsPass() {
  return new IA64BranchHints();
}
