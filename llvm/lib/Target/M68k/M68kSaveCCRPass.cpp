//===-- M68kSaveCCRPass.cpp - Save the condition codes without SR -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// When an instruction that changes the condition codes (a MOVE to memory,
/// for example) comes between the instruction that sets them and their
/// users, instruction selection saves CCR in a data register and restores
/// it before the users. The 68000 has no MOVE from CCR, so the save is a
/// MOVE from SR. On the 68010 and later, MOVE from SR is privileged: code
/// for the 68000 then traps on these CPUs when it runs in user mode (on an
/// Amiga 1200, for example).
///
/// For the 68000, this pass replaces such a save and restore when all of the
/// users after the restore are conditional branches (Bcc) or Scc: at the
/// save, an Scc for each condition that the users test keeps the result in a
/// data register (Scc does not change CCR and is not privileged). Before each
/// user, a compare of that register with zero sets Z again, and the user
/// tests "not equal". Other saves are kept.
///
//===----------------------------------------------------------------------===//

#include "M68k.h"
#include "M68kInstrInfo.h"
#include "M68kSubtarget.h"

#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"

using namespace llvm;

#define DEBUG_TYPE "m68k-save-ccr"
#define PASS_NAME "M68k save CCR without MOVE from SR"

namespace {

/// Returns the condition that the Scc opcode OPC tests, or COND_INVALID.
M68k::CondCode getCondFromSetOpc(unsigned Opc) {
  switch (Opc) {
  default:
    return M68k::COND_INVALID;
  case M68k::SETd8eq:
    return M68k::COND_EQ;
  case M68k::SETd8ne:
    return M68k::COND_NE;
  case M68k::SETd8lt:
    return M68k::COND_LT;
  case M68k::SETd8le:
    return M68k::COND_LE;
  case M68k::SETd8gt:
    return M68k::COND_GT;
  case M68k::SETd8ge:
    return M68k::COND_GE;
  case M68k::SETd8cs:
    return M68k::COND_CS;
  case M68k::SETd8ls:
    return M68k::COND_LS;
  case M68k::SETd8hi:
    return M68k::COND_HI;
  case M68k::SETd8cc:
    return M68k::COND_CC;
  case M68k::SETd8mi:
    return M68k::COND_MI;
  case M68k::SETd8pl:
    return M68k::COND_PL;
  case M68k::SETd8vs:
    return M68k::COND_VS;
  case M68k::SETd8vc:
    return M68k::COND_VC;
  }
}

/// Returns the Scc opcode that tests the condition CC.
unsigned getSetOpcFromCond(M68k::CondCode CC) {
  switch (CC) {
  default:
    llvm_unreachable("Illegal condition code!");
  case M68k::COND_EQ:
    return M68k::SETd8eq;
  case M68k::COND_NE:
    return M68k::SETd8ne;
  case M68k::COND_LT:
    return M68k::SETd8lt;
  case M68k::COND_LE:
    return M68k::SETd8le;
  case M68k::COND_GT:
    return M68k::SETd8gt;
  case M68k::COND_GE:
    return M68k::SETd8ge;
  case M68k::COND_CS:
    return M68k::SETd8cs;
  case M68k::COND_LS:
    return M68k::SETd8ls;
  case M68k::COND_HI:
    return M68k::SETd8hi;
  case M68k::COND_CC:
    return M68k::SETd8cc;
  case M68k::COND_MI:
    return M68k::SETd8mi;
  case M68k::COND_PL:
    return M68k::SETd8pl;
  case M68k::COND_VS:
    return M68k::SETd8vs;
  case M68k::COND_VC:
    return M68k::SETd8vc;
  }
}

/// Returns the condition that the user MI of CCR tests, if it is a Bcc or an
/// Scc, or else COND_INVALID.
M68k::CondCode getUserCond(const MachineInstr &MI) {
  M68k::CondCode CC = M68k::getCondFromBranchOpc(MI.getOpcode());
  if (CC != M68k::COND_INVALID)
    return CC;
  return getCondFromSetOpc(MI.getOpcode());
}

/// Lowers the saves of CCR on the 68000. The legacy and the new pass manager
/// passes both use this class.
class M68kSaveCCRImpl {
public:
  bool run(MachineFunction &MF);

private:
  bool lowerSave(MachineInstr &Save, MachineRegisterInfo &MRI,
                 const M68kInstrInfo &TII);
};

/// The legacy pass manager wrapper of M68kSaveCCRImpl.
class M68kSaveCCRLegacy : public MachineFunctionPass {
public:
  static char ID;
  M68kSaveCCRLegacy() : MachineFunctionPass(ID) {}

  /// Runs the lowering on the function MF.
  bool runOnMachineFunction(MachineFunction &MF) override {
    return M68kSaveCCRImpl().run(MF);
  }
  StringRef getPassName() const override { return PASS_NAME; }

  /// The pass changes no block and no edge.
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.setPreservesCFG();
    MachineFunctionPass::getAnalysisUsage(AU);
  }
};

/// Collects in USERS the users of CCR after the restore RESTORE, up to the
/// next instruction that sets CCR. Returns false if a user is not a Bcc or
/// an Scc, or if CCR stays live after the end of the block.
bool collectUsers(MachineInstr &Restore, SmallVectorImpl<MachineInstr *> &Users) {
  MachineBasicBlock &MBB = *Restore.getParent();
  for (MachineBasicBlock::iterator I = std::next(Restore.getIterator()),
                                   E = MBB.end();
       I != E; ++I) {
    if (I->isDebugInstr())
      continue;
    if (I->readsRegister(M68k::CCR, /*TRI=*/nullptr)) {
      if (getUserCond(*I) == M68k::COND_INVALID)
        return false;
      Users.push_back(&*I);
    }
    if (I->modifiesRegister(M68k::CCR, /*TRI=*/nullptr))
      return true;
  }
  for (const MachineBasicBlock *Succ : MBB.successors())
    if (Succ->isLiveIn(M68k::CCR))
      return false;
  return true;
}

/// Replaces the save SAVE (%x = COPY $ccr) and its restores ($ccr = COPY %x)
/// with Scc and compares. Returns true if it did.
bool M68kSaveCCRImpl::lowerSave(MachineInstr &Save, MachineRegisterInfo &MRI,
                            const M68kInstrInfo &TII) {
  Register Saved = Save.getOperand(0).getReg();
  SmallVector<MachineInstr *, 4> Restores, Users;
  for (MachineInstr &UseMI : MRI.use_nodbg_instructions(Saved)) {
    // The save dominates its restores (SSA), so the Scc at the save does
    // too, also for a restore in another block.
    if (!UseMI.isCopy() || UseMI.getOperand(0).getReg() != M68k::CCR)
      return false;
    Restores.push_back(&UseMI);
  }
  for (MachineInstr *Restore : Restores)
    if (!collectUsers(*Restore, Users))
      return false;

  // One Scc at the save for each condition that the users test.
  MachineBasicBlock &MBB = *Save.getParent();
  const DebugLoc &DL = Save.getDebugLoc();
  SmallDenseMap<unsigned, Register, 4> CondReg;
  for (MachineInstr *User : Users) {
    M68k::CondCode CC = getUserCond(*User);
    if (CondReg.count(CC))
      continue;
    Register R = MRI.createVirtualRegister(&M68k::DR8RegClass);
    BuildMI(MBB, Save, DL, TII.get(getSetOpcFromCond(CC)), R)
        .addReg(M68k::CCR, RegState::Implicit);
    CondReg[CC] = R;
  }

  // Before each user, set Z from the saved condition, and test "not equal".
  for (MachineInstr *User : Users) {
    M68k::CondCode CC = getUserCond(*User);
    MachineBasicBlock &UMBB = *User->getParent();
    BuildMI(UMBB, User, User->getDebugLoc(), TII.get(M68k::CMP8di))
        .addImm(0)
        .addReg(CondReg[CC]);
    bool IsBranch = M68k::getCondFromBranchOpc(User->getOpcode()) !=
                    M68k::COND_INVALID;
    User->setDesc(TII.get(IsBranch ? M68k::GetCondBranchFromCond(M68k::COND_NE)
                                   : getSetOpcFromCond(M68k::COND_NE)));
  }
  for (MachineInstr *Restore : Restores)
    Restore->eraseFromParent();
  Save.eraseFromParent();
  return true;
}

/// Lowers each save of CCR in a 68000 function that the pass can lower.
bool M68kSaveCCRImpl::run(MachineFunction &MF) {
  const auto &STI = MF.getSubtarget<M68kSubtarget>();
  if (!STI.isM68000())
    return false;
  const auto &TII = *STI.getInstrInfo();
  MachineRegisterInfo &MRI = MF.getRegInfo();
  SmallVector<MachineInstr *, 8> Saves;
  for (MachineBasicBlock &MBB : MF)
    for (MachineInstr &MI : MBB)
      if (MI.isCopy() && MI.getOperand(1).getReg() == M68k::CCR &&
          MI.getOperand(0).getReg().isVirtual())
        Saves.push_back(&MI);
  bool Changed = false;
  for (MachineInstr *Save : Saves)
    Changed |= lowerSave(*Save, MRI, TII);
  return Changed;
}

} // namespace

char M68kSaveCCRLegacy::ID = 0;

INITIALIZE_PASS(M68kSaveCCRLegacy, DEBUG_TYPE, PASS_NAME, false, false)

/// Runs the lowering on the function MF in the new pass manager.
PreservedAnalyses M68kSaveCCRPass::run(MachineFunction &MF,
                                       MachineFunctionAnalysisManager &) {
  if (!M68kSaveCCRImpl().run(MF))
    return PreservedAnalyses::all();
  PreservedAnalyses PA = getMachineFunctionPassPreservedAnalyses();
  PA.preserveSet<CFGAnalyses>();
  return PA;
}

/// Returns a new pass that saves CCR without MOVE from SR on the 68000.
FunctionPass *llvm::createM68kSaveCCRLegacyPass() {
  return new M68kSaveCCRLegacy();
}
