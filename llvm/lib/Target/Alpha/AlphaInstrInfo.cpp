//===-- AlphaInstrInfo.cpp - Alpha instruction information ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "AlphaInstrInfo.h"
#include "AlphaSubtarget.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineMemOperand.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Target/TargetMachine.h"

using namespace llvm;

#define GET_INSTRINFO_CTOR_DTOR
#include "AlphaGenInstrInfo.inc"

/// Make the instruction information.
AlphaInstrInfo::AlphaInstrInfo(const AlphaSubtarget &STI)
    : AlphaGenInstrInfo(STI, RI, Alpha::ADJCALLSTACKDOWN,
                        Alpha::ADJCALLSTACKUP),
      RI() {}

/// Copy SrcReg to DestReg: "bis src, src, dst" for integer registers,
/// "cpys src, src, dst" for floating-point registers, and ITOFT or FTOIT
/// between the register files.
void AlphaInstrInfo::copyPhysReg(MachineBasicBlock &MBB,
                                 MachineBasicBlock::iterator MI,
                                 const DebugLoc &DL, Register DestReg,
                                 Register SrcReg, bool KillSrc,
                                 bool RenamableDest, bool RenamableSrc) const {
  bool DestFP = Alpha::F8RCRegClass.contains(DestReg);
  bool SrcFP = Alpha::F8RCRegClass.contains(SrcReg);
  if (DestFP != SrcFP) {
    // A move between the register files needs FIX. The lowering moves
    // values through a stack slot on the other CPUs, so this copy occurs
    // only with FIX.
    if (!MBB.getParent()->getSubtarget<AlphaSubtarget>().hasFIX())
      report_fatal_error("Alpha: a copy between the integer and the "
                         "floating-point registers needs FIX");
    BuildMI(MBB, MI, DL, get(DestFP ? Alpha::ITOFT : Alpha::FTOIT), DestReg)
        .addReg(SrcReg, getKillRegState(KillSrc));
    return;
  }
  unsigned Opc = DestFP ? Alpha::CPYS : Alpha::BISr;
  BuildMI(MBB, MI, DL, get(Opc), DestReg)
      .addReg(SrcReg)
      .addReg(SrcReg, getKillRegState(KillSrc));
}

/// Return the memory operand of an access to a stack slot.
static MachineMemOperand *getSlotMemOperand(MachineBasicBlock &MBB, int FI,
                                            MachineMemOperand::Flags Flags) {
  MachineFunction &MF = *MBB.getParent();
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  return MF.getMachineMemOperand(MachinePointerInfo::getFixedStack(MF, FI),
                                 Flags, MFI.getObjectSize(FI),
                                 MFI.getObjectAlign(FI));
}

/// Store a register to a stack slot: STQ for an integer register, STT for a
/// floating-point register. STT keeps all the bits of the register.
void AlphaInstrInfo::storeRegToStackSlot(MachineBasicBlock &MBB,
                                         MachineBasicBlock::iterator MI,
                                         Register SrcReg, bool IsKill, int FI,
                                         const TargetRegisterClass *RC,
                                         Register VReg,
                                         MachineInstr::MIFlag Flags) const {
  unsigned Opc =
      Alpha::F8RCRegClass.hasSubClassEq(RC) ? Alpha::STT : Alpha::STQ;
  BuildMI(MBB, MI, DebugLoc(), get(Opc))
      .addReg(SrcReg, getKillRegState(IsKill))
      .addImm(0)
      .addFrameIndex(FI)
      .addMemOperand(getSlotMemOperand(MBB, FI, MachineMemOperand::MOStore))
      .setMIFlag(Flags);
}

/// Load a register from a stack slot: LDQ for an integer register, LDT for a
/// floating-point register.
void AlphaInstrInfo::loadRegFromStackSlot(MachineBasicBlock &MBB,
                                          MachineBasicBlock::iterator MI,
                                          Register DestReg, int FI,
                                          const TargetRegisterClass *RC,
                                          Register VReg, unsigned SubReg,
                                          MachineInstr::MIFlag Flags) const {
  unsigned Opc =
      Alpha::F8RCRegClass.hasSubClassEq(RC) ? Alpha::LDT : Alpha::LDQ;
  BuildMI(MBB, MI, DebugLoc(), get(Opc), DestReg)
      .addImm(0)
      .addFrameIndex(FI)
      .addMemOperand(getSlotMemOperand(MBB, FI, MachineMemOperand::MOLoad))
      .setMIFlag(Flags);
}

/// Return true if operands Disp and Disp + 1 of MI are "0(FI)". Set
/// FrameIndex to FI.
static bool isSlotAccess(const MachineInstr &MI, unsigned Disp,
                         int &FrameIndex) {
  const MachineOperand &Base = MI.getOperand(Disp + 1);
  if (!Base.isFI() || !MI.getOperand(Disp).isImm() ||
      MI.getOperand(Disp).getImm() != 0)
    return false;
  FrameIndex = Base.getIndex();
  return true;
}

/// Return the register that MI loads from a stack slot, or no register.
Register AlphaInstrInfo::isLoadFromStackSlot(const MachineInstr &MI,
                                             int &FrameIndex) const {
  switch (MI.getOpcode()) {
  case Alpha::LDQ:
  case Alpha::LDT:
    if (isSlotAccess(MI, 1, FrameIndex))
      return MI.getOperand(0).getReg();
    break;
  default:
    break;
  }
  return Register();
}

/// Return the register that MI stores to a stack slot, or no register.
Register AlphaInstrInfo::isStoreToStackSlot(const MachineInstr &MI,
                                            int &FrameIndex) const {
  switch (MI.getOpcode()) {
  case Alpha::STQ:
  case Alpha::STT:
    if (isSlotAccess(MI, 1, FrameIndex))
      return MI.getOperand(0).getReg();
    break;
  default:
    break;
  }
  return Register();
}

/// Return the opcode of the branch with the opposite condition, or 0 if
/// Opc is not a conditional branch.
static unsigned getOppositeBranch(unsigned Opc) {
  switch (Opc) {
  case Alpha::BEQ:
    return Alpha::BNE;
  case Alpha::BNE:
    return Alpha::BEQ;
  case Alpha::BLT:
    return Alpha::BGE;
  case Alpha::BGE:
    return Alpha::BLT;
  case Alpha::BLE:
    return Alpha::BGT;
  case Alpha::BGT:
    return Alpha::BLE;
  case Alpha::BLBC:
    return Alpha::BLBS;
  case Alpha::BLBS:
    return Alpha::BLBC;
  case Alpha::FBEQ:
    return Alpha::FBNE;
  case Alpha::FBNE:
    return Alpha::FBEQ;
  case Alpha::FBLT:
    return Alpha::FBGE;
  case Alpha::FBGE:
    return Alpha::FBLT;
  case Alpha::FBLE:
    return Alpha::FBGT;
  case Alpha::FBGT:
    return Alpha::FBLE;
  default:
    return 0;
  }
}

/// Return the branch target of a branch instruction.
MachineBasicBlock *
AlphaInstrInfo::getBranchDestBlock(const MachineInstr &MI) const {
  return MI.getOperand(MI.getNumExplicitOperands() - 1).getMBB();
}

/// Find the branches at the end of MBB. Return true if the code cannot
/// analyze them. A conditional branch puts its opcode and its register in
/// Cond.
bool AlphaInstrInfo::analyzeBranch(MachineBasicBlock &MBB,
                                   MachineBasicBlock *&TBB,
                                   MachineBasicBlock *&FBB,
                                   SmallVectorImpl<MachineOperand> &Cond,
                                   bool AllowModify) const {
  TBB = FBB = nullptr;
  Cond.clear();

  MachineBasicBlock::iterator I = MBB.getLastNonDebugInstr();
  if (I == MBB.end() || !isUnpredicatedTerminator(*I))
    return false;

  // Find the first terminator, and count the terminators.
  MachineBasicBlock::iterator FirstUncond = MBB.end();
  int NumTerminators = 0;
  for (auto J = I.getReverse(); J != MBB.rend() && isUnpredicatedTerminator(*J);
       ++J) {
    ++NumTerminators;
    if (J->getOpcode() == Alpha::BRuncond)
      FirstUncond = J.getReverse();
  }

  // Remove the instructions after the first unconditional branch.
  if (AllowModify && FirstUncond != MBB.end()) {
    while (std::next(FirstUncond) != MBB.end()) {
      std::next(FirstUncond)->eraseFromParent();
      --NumTerminators;
    }
    I = FirstUncond;
  }

  auto IsCondBranch = [](const MachineInstr &MI) {
    return getOppositeBranch(MI.getOpcode()) != 0;
  };

  // One terminator: an unconditional or a conditional branch.
  if (NumTerminators == 1) {
    if (I->getOpcode() == Alpha::BRuncond) {
      TBB = I->getOperand(0).getMBB();
      return false;
    }
    if (IsCondBranch(*I)) {
      TBB = I->getOperand(1).getMBB();
      Cond.push_back(MachineOperand::CreateImm(I->getOpcode()));
      Cond.push_back(I->getOperand(0));
      return false;
    }
    return true;
  }

  // Two terminators: a conditional branch, then an unconditional branch.
  if (NumTerminators == 2 && I->getOpcode() == Alpha::BRuncond &&
      IsCondBranch(*std::prev(I))) {
    MachineInstr &CondMI = *std::prev(I);
    TBB = CondMI.getOperand(1).getMBB();
    Cond.push_back(MachineOperand::CreateImm(CondMI.getOpcode()));
    Cond.push_back(CondMI.getOperand(0));
    FBB = I->getOperand(0).getMBB();
    return false;
  }
  return true;
}

/// Remove the branches at the end of MBB. Return the number of removed
/// instructions.
unsigned AlphaInstrInfo::removeBranch(MachineBasicBlock &MBB,
                                      int *BytesRemoved) const {
  unsigned Count = 0;
  MachineBasicBlock::iterator I = MBB.getLastNonDebugInstr();
  while (I != MBB.end() && (I->getOpcode() == Alpha::BRuncond ||
                            getOppositeBranch(I->getOpcode()) != 0)) {
    I->eraseFromParent();
    ++Count;
    I = MBB.getLastNonDebugInstr();
  }
  if (BytesRemoved)
    *BytesRemoved = Count * 4;
  return Count;
}

/// Add the branches to TBB and FBB at the end of MBB. Return the number of
/// added instructions.
unsigned AlphaInstrInfo::insertBranch(
    MachineBasicBlock &MBB, MachineBasicBlock *TBB, MachineBasicBlock *FBB,
    ArrayRef<MachineOperand> Cond, const DebugLoc &DL, int *BytesAdded) const {
  assert(TBB && "no branch target");
  unsigned Count = 1;
  if (Cond.empty()) {
    BuildMI(&MBB, DL, get(Alpha::BRuncond)).addMBB(TBB);
  } else {
    BuildMI(&MBB, DL, get(Cond[0].getImm())).add(Cond[1]).addMBB(TBB);
    if (FBB) {
      BuildMI(&MBB, DL, get(Alpha::BRuncond)).addMBB(FBB);
      ++Count;
    }
  }
  if (BytesAdded)
    *BytesAdded = Count * 4;
  return Count;
}

/// Invert the condition of a branch.
bool AlphaInstrInfo::reverseBranchCondition(
    SmallVectorImpl<MachineOperand> &Cond) const {
  Cond[0].setImm(getOppositeBranch(Cond[0].getImm()));
  return false;
}

/// Expand RETURN to "ret zero, (ra), 1". Return false for the other
/// instructions.
bool AlphaInstrInfo::expandPostRAPseudo(MachineInstr &MI) const {
  if (MI.getOpcode() != Alpha::RETURN)
    return false;
  BuildMI(*MI.getParent(), MI, MI.getDebugLoc(), get(Alpha::RET), Alpha::R31)
      .addReg(Alpha::R26)
      .addImm(1)
      .copyImplicitOps(MI);
  MI.eraseFromParent();
  return true;
}

/// Return the size of MI in bytes. Each instruction is 4 bytes. The
/// pseudo-instructions of the code generator have no size.
unsigned AlphaInstrInfo::getInstSizeInBytes(const MachineInstr &MI) const {
  if (MI.isMetaInstruction())
    return 0;
  switch (MI.getOpcode()) {
  case Alpha::ADJCALLSTACKDOWN:
  case Alpha::ADJCALLSTACKUP:
    return 0;
  case TargetOpcode::INLINEASM:
  case TargetOpcode::INLINEASM_BR: {
    const MachineFunction &MF = *MI.getParent()->getParent();
    return getInlineAsmLength(MI.getOperand(0).getSymbolName(),
                              MF.getTarget().getMCAsmInfo());
  }
  default:
    return 4;
  }
}

/// Add Amount to SrcReg and put the result in DestReg. A 16-bit amount uses
/// one LDA. A 32-bit amount uses LDAH for the high part, then LDA for the
/// low part.
void AlphaInstrInfo::addImmediate(MachineBasicBlock &MBB,
                                  MachineBasicBlock::iterator MI,
                                  const DebugLoc &DL, Register DestReg,
                                  Register SrcReg, int64_t Amount,
                                  MachineInstr::MIFlag Flag) const {
  int64_t Lo = SignExtend64<16>(Amount);
  int64_t Hi = (Amount - Lo) >> 16;
  if (!isInt<16>(Hi))
    report_fatal_error("Alpha: stack frame is too large");
  if (Hi != 0) {
    BuildMI(MBB, MI, DL, get(Alpha::LDAH), DestReg)
        .addImm(Hi)
        .addReg(SrcReg)
        .setMIFlag(Flag);
    SrcReg = DestReg;
  }
  if (Lo != 0 || Hi == 0)
    BuildMI(MBB, MI, DL, get(Alpha::LDA), DestReg)
        .addImm(Lo)
        .addReg(SrcReg)
        .setMIFlag(Flag);
}

bool AlphaInstrInfo::isSchedulingBoundary(const MachineInstr &MI,
                                          const MachineBasicBlock *MBB,
                                          const MachineFunction &MF) const {
  if (MI.getFlag(MachineInstr::FrameSetup) ||
      MI.getFlag(MachineInstr::FrameDestroy))
    return true;
  return TargetInstrInfo::isSchedulingBoundary(MI, MBB, MF);
}
