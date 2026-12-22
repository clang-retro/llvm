//===-- SuperHFixedRegs.cpp - Use r0 and fr0 through copies ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Many SuperH instructions use r0 or fr0 as a fixed operand: and #imm,r0,
// mov.b @(disp,rn),r0, mov.l @(r0,rm),rn, mova, fmac fr0,frm,frn. Their
// operand classes (R0C, FR0C) have one register.
//
// A virtual register of a one-register class is a problem. Machine CSE and
// the coalescer join copies into it, and then its live range can cross
// another use of r0, so that the allocation fails. This pass runs after the
// instruction selector. It replaces each such operand with the physical
// register and a copy next to the instruction:
//
//   $r0 = COPY %a            (for a use)
//   $r0 = AND_ri $r0, 3
//   %b = COPY $r0            (for a def)
//
// The live range of the physical register is then one instruction long.
// The allocator uses the copies as hints, so it can still give %a and %b
// the register r0 and remove the copies.
//
//===----------------------------------------------------------------------===//

#include "SuperH.h"
#include "SuperHInstrInfo.h"
#include "SuperHSubtarget.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"

using namespace llvm;

#define DEBUG_TYPE "superh-fixed-regs"

STATISTIC(NumFixed, "Number of operands moved to r0 or fr0 through a copy");

namespace {

/// Replaces the one-register-class operands with physical registers.
class SuperHFixedRegs : public MachineFunctionPass {
public:
  static char ID;

  /// Makes the pass.
  SuperHFixedRegs() : MachineFunctionPass(ID) {}

  /// Returns the name of the pass.
  StringRef getPassName() const override {
    return "SuperH fixed register operands";
  }

  /// Rewrites the operands of each instruction of the function.
  bool runOnMachineFunction(MachineFunction &MF) override;

  /// Tells that the CFG does not change.
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.setPreservesCFG();
    MachineFunctionPass::getAnalysisUsage(AU);
  }

private:
  const SuperHInstrInfo *TII = nullptr;
  const TargetRegisterInfo *TRI = nullptr;
  MachineRegisterInfo *MRI = nullptr;

  /// Rewrites the operands of MI. Returns true if it changed MI.
  bool rewrite(MachineInstr &MI);

  /// Returns the class without the one-register limit: GPR for R0C, FPR32
  /// for FR0C.
  const TargetRegisterClass *getWideClass(const TargetRegisterClass *RC) const;
};

} // end anonymous namespace

char SuperHFixedRegs::ID = 0;

INITIALIZE_PASS(SuperHFixedRegs, DEBUG_TYPE, "SuperH fixed register operands",
                false, false)

/// Makes the fixed register pass.
FunctionPass *llvm::createSuperHFixedRegsPass() {
  return new SuperHFixedRegs();
}

/// Returns GPR for a class in GPR and FPR32 for a class in FPR32.
const TargetRegisterClass *
SuperHFixedRegs::getWideClass(const TargetRegisterClass *RC) const {
  if (SH::GPRRegClass.hasSubClassEq(RC))
    return &SH::GPRRegClass;
  if (SH::FPR32RegClass.hasSubClassEq(RC))
    return &SH::FPR32RegClass;
  return RC;
}

/// Rewrites each explicit virtual register operand of MI whose class has
/// one register. A use gets a copy in front of MI, a def a copy after MI.
/// A tied use and def share the physical register, so both copies are
/// needed and correct.
bool SuperHFixedRegs::rewrite(MachineInstr &MI) {
  if (MI.isCopy() || MI.isInlineAsm() || MI.isDebugInstr())
    return false;
  const MCInstrDesc &Desc = MI.getDesc();
  MachineBasicBlock &MBB = *MI.getParent();
  bool Changed = false;
  unsigned E = std::min<unsigned>(Desc.getNumOperands(), MI.getNumOperands());
  for (unsigned I = 0; I != E; ++I) {
    MachineOperand &MO = MI.getOperand(I);
    if (!MO.isReg() || !MO.getReg().isVirtual())
      continue;
    const TargetRegisterClass *RC = TII->getRegClass(Desc, I);
    if (!RC || RC->getNumRegs() != 1)
      continue;
    MCRegister Phys = *RC->begin();
    Register VReg = MO.getReg();
    const TargetRegisterClass *Wide = getWideClass(MRI->getRegClass(VReg));
    MRI->setRegClass(VReg, Wide);
    if (MO.isDef()) {
      // A dead def needs no copy: the physical register stays dead.
      if (!MO.isDead() && !MRI->use_nodbg_empty(VReg))
        BuildMI(MBB, std::next(MI.getIterator()), MI.getDebugLoc(),
                TII->get(TargetOpcode::COPY), VReg)
            .addReg(Phys, RegState::Kill);
      else
        MO.setIsDead(true);
      MO.setReg(Phys);
    } else {
      BuildMI(MBB, MI.getIterator(), MI.getDebugLoc(),
              TII->get(TargetOpcode::COPY), Phys)
          .addReg(VReg, getKillRegState(MO.isKill()));
      MO.setReg(Phys);
      MO.setIsKill(true);
    }
    ++NumFixed;
    Changed = true;
  }
  return Changed;
}

/// Rewrites the instructions, then widens the class of each virtual
/// register that still has a one-register class (for example the result of
/// a COPY_TO_REGCLASS that only the rewritten operands used).
bool SuperHFixedRegs::runOnMachineFunction(MachineFunction &MF) {
  const SuperHSubtarget &STI = MF.getSubtarget<SuperHSubtarget>();
  // SHmedia instructions have no fixed operand registers.
  if (STI.inSHmedia())
    return false;
  TII = STI.getInstrInfo();
  TRI = STI.getRegisterInfo();
  MRI = &MF.getRegInfo();

  bool Changed = false;
  for (MachineBasicBlock &MBB : MF)
    for (MachineInstr &MI : llvm::make_early_inc_range(MBB))
      Changed |= rewrite(MI);

  for (unsigned I = 0, E = MRI->getNumVirtRegs(); I != E; ++I) {
    Register Reg = Register::index2VirtReg(I);
    if (MRI->reg_nodbg_empty(Reg))
      continue;
    const TargetRegisterClass *RC = MRI->getRegClassOrNull(Reg);
    if (RC && RC->getNumRegs() == 1) {
      MRI->setRegClass(Reg, getWideClass(RC));
      Changed = true;
    }
  }
  return Changed;
}
