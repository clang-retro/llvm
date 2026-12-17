//===-- IA64SaveLoopCount.cpp - Preserve ar.lc across a function ----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The software conventions make ar.lc preserved across calls. A function
// that writes ar.lc (a counted loop with br.cloop) must give the caller its
// ar.lc back. This pass runs before register allocation. It copies ar.lc to
// a virtual register at the function entry and writes it back before each
// return. The register allocator keeps the copy in a stacked register or
// spills it.
//
//===----------------------------------------------------------------------===//

#include "IA64.h"
#include "IA64InstrInfo.h"
#include "IA64Subtarget.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"

using namespace llvm;

#define DEBUG_TYPE "ia64-save-lc"

namespace {
class IA64SaveLoopCount : public MachineFunctionPass {
public:
  static char ID;
  IA64SaveLoopCount() : MachineFunctionPass(ID) {}

  /// Return the name of the pass.
  StringRef getPassName() const override { return "IA64 save ar.lc"; }

  /// Save and restore ar.lc if \p MF writes it. Return true if \p MF changed.
  bool runOnMachineFunction(MachineFunction &MF) override;
};
} // end anonymous namespace

char IA64SaveLoopCount::ID = 0;

/// Copy ar.lc at the entry and write it back before each return.
bool IA64SaveLoopCount::runOnMachineFunction(MachineFunction &MF) {
  bool WritesLC = false;
  for (const MachineBasicBlock &MBB : MF)
    for (const MachineInstr &MI : MBB)
      if (MI.getOpcode() == IA64::MOV_TO_AR_LC)
        WritesLC = true;
  if (!WritesLC)
    return false;

  const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
  MachineRegisterInfo &MRI = MF.getRegInfo();
  Register Saved = MRI.createVirtualRegister(&IA64::GRRegClass);

  MachineBasicBlock &Entry = MF.front();
  BuildMI(Entry, Entry.getFirstNonPHI(), DebugLoc(),
          TII.get(IA64::MOV_FROM_AR_LC), Saved);

  for (MachineBasicBlock &MBB : MF) {
    if (!MBB.isReturnBlock())
      continue;
    MachineBasicBlock::iterator Term = MBB.getFirstTerminator();
    DebugLoc DL = Term != MBB.end() ? Term->getDebugLoc() : DebugLoc();
    BuildMI(MBB, Term, DL, TII.get(IA64::MOV_TO_AR_LC)).addReg(Saved);
  }
  return true;
}

/// Make the pass that preserves ar.lc.
FunctionPass *llvm::createIA64SaveLoopCountPass() {
  return new IA64SaveLoopCount();
}
