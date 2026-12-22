//===-- SuperHInstrInfo.cpp - SuperH instruction information --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SuperH instruction information: copies, spills,
// branches and the expansion of the pseudo instructions.
//
//===----------------------------------------------------------------------===//

#include "SuperHInstrInfo.h"
#include "MCTargetDesc/SuperHBaseInfo.h"
#include "SuperHConstantPoolValue.h"
#include "SuperHSubtarget.h"
#include "llvm/CodeGen/MachineConstantPool.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/IR/Constants.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/Target/TargetMachine.h"

using namespace llvm;

#define GET_INSTRINFO_CTOR_DTOR
#include "SuperHGenInstrInfo.inc"

/// Make the instruction information.
SuperHInstrInfo::SuperHInstrInfo(const SuperHSubtarget &STI)
    : SuperHGenInstrInfo(STI, RI, SH::ADJCALLSTACKDOWN, SH::ADJCALLSTACKUP),
      RI(), STI(STI) {}

/// Copy SrcReg to DestReg. A copy between the general and the floating-
/// point registers goes through FPUL.
void SuperHInstrInfo::copyPhysReg(MachineBasicBlock &MBB,
                                  MachineBasicBlock::iterator MI,
                                  const DebugLoc &DL, Register DestReg,
                                  Register SrcReg, bool KillSrc,
                                  bool RenamableDest, bool RenamableSrc) const {
  if (STI.inSHmedia() && copySMRegister(MBB, MI, DL, DestReg, SrcReg, KillSrc))
    return;
  auto In = [&](const TargetRegisterClass &RC, Register R) {
    return RC.contains(R);
  };
  RegState KillFlag = getKillRegState(KillSrc);

  if (In(SH::GPRRegClass, DestReg) && In(SH::GPRRegClass, SrcReg)) {
    BuildMI(MBB, MI, DL, get(SH::MOVrr), DestReg).addReg(SrcReg, KillFlag);
    return;
  }
  if (In(SH::FPR32RegClass, DestReg) && In(SH::FPR32RegClass, SrcReg)) {
    BuildMI(MBB, MI, DL, get(SH::FMOV), DestReg).addReg(SrcReg, KillFlag);
    return;
  }
  if (In(SH::DR64RegClass, DestReg) && In(SH::DR64RegClass, SrcReg)) {
    // FPSCR.SZ is 0: copy the two halves.
    for (unsigned Sub : {SH::sub_fhi, SH::sub_flo})
      BuildMI(MBB, MI, DL, get(SH::FMOV), RI.getSubReg(DestReg, Sub))
          .addReg(RI.getSubReg(SrcReg, Sub), KillFlag);
    return;
  }
  if (DestReg == SH::FPUL) {
    if (In(SH::GPRRegClass, SrcReg)) {
      BuildMI(MBB, MI, DL, get(SH::LDS_FPUL), SH::FPUL)
          .addReg(SrcReg, KillFlag);
      return;
    }
    if (In(SH::FPR32RegClass, SrcReg)) {
      BuildMI(MBB, MI, DL, get(SH::FLDS), SH::FPUL).addReg(SrcReg, KillFlag);
      return;
    }
  }
  if (SrcReg == SH::FPUL) {
    if (In(SH::GPRRegClass, DestReg)) {
      BuildMI(MBB, MI, DL, get(SH::STS_FPUL), DestReg).addReg(SrcReg, KillFlag);
      return;
    }
    if (In(SH::FPR32RegClass, DestReg)) {
      BuildMI(MBB, MI, DL, get(SH::FSTS), DestReg).addReg(SrcReg, KillFlag);
      return;
    }
  }
  if (In(SH::GPRRegClass, DestReg)) {
    unsigned Opc = SrcReg == SH::MACL   ? SH::MACL_ST
                   : SrcReg == SH::MACH ? SH::MACH_ST
                   : SrcReg == SH::PR   ? SH::PR_ST
                   : SrcReg == SH::GBR  ? SH::GBR_ST
                   : SrcReg == SH::T    ? SH::MOVT
                                        : 0;
    if (Opc) {
      BuildMI(MBB, MI, DL, get(Opc), DestReg);
      return;
    }
    if (In(SH::FPR32RegClass, SrcReg)) {
      // FPUL is a scratch register here.
      BuildMI(MBB, MI, DL, get(SH::FLDS), SH::FPUL).addReg(SrcReg, KillFlag);
      BuildMI(MBB, MI, DL, get(SH::STS_FPUL), DestReg)
          .addReg(SH::FPUL, RegState::Kill);
      return;
    }
  }
  if (In(SH::GPRRegClass, SrcReg)) {
    unsigned Opc = DestReg == SH::MACL   ? SH::MACL_LD
                   : DestReg == SH::MACH ? SH::MACH_LD
                   : DestReg == SH::PR   ? SH::PR_LD
                   : DestReg == SH::GBR  ? SH::GBR_LD
                                         : 0;
    if (Opc) {
      BuildMI(MBB, MI, DL, get(Opc)).addReg(SrcReg, KillFlag);
      return;
    }
    if (In(SH::FPR32RegClass, DestReg)) {
      BuildMI(MBB, MI, DL, get(SH::LDS_FPUL), SH::FPUL)
          .addReg(SrcReg, KillFlag);
      BuildMI(MBB, MI, DL, get(SH::FSTS), DestReg)
          .addReg(SH::FPUL, RegState::Kill);
      return;
    }
  }
  llvm_unreachable("cannot copy between these registers");
}

/// Store a register to a stack slot.
void SuperHInstrInfo::storeRegToStackSlot(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI, Register SrcReg,
    bool IsKill, int FrameIndex, const TargetRegisterClass *RC, Register VReg,
    MachineInstr::MIFlag Flags) const {
  DebugLoc DL = MI != MBB.end() ? MI->getDebugLoc() : DebugLoc();
  MachineFunction &MF = *MBB.getParent();
  MachineFrameInfo &MFI = MF.getFrameInfo();
  MachineMemOperand *MMO = MF.getMachineMemOperand(
      MachinePointerInfo::getFixedStack(MF, FrameIndex),
      MachineMemOperand::MOStore, MFI.getObjectSize(FrameIndex),
      MFI.getObjectAlign(FrameIndex));
  RegState KillFlag = getKillRegState(IsKill);

  // SHmedia: st.q, 8 bytes for an i32 or an i64 value.
  if (STI.inSHmedia()) {
    assert(SH::SMGPRRegClass.hasSubClassEq(RC) &&
           "cannot spill this SHmedia register class");
    BuildMI(MBB, MI, DL, get(SH::SM_ST_Q))
        .addFrameIndex(FrameIndex)
        .addImm(0)
        .addReg(SrcReg, KillFlag)
        .addMemOperand(MMO)
        .setMIFlag(Flags);
    return;
  }

  if (SH::GPRRegClass.hasSubClassEq(RC)) {
    BuildMI(MBB, MI, DL, get(SH::MOVL_STD))
        .addReg(SrcReg, KillFlag)
        .addFrameIndex(FrameIndex)
        .addImm(0)
        .addMemOperand(MMO)
        .setMIFlag(Flags);
    return;
  }
  // The SH-2A has fmov.s with a displacement.
  if (SH::FPR32RegClass.hasSubClassEq(RC) &&
      MF.getSubtarget<SuperHSubtarget>().hasSH2A()) {
    BuildMI(MBB, MI, DL, get(SH::FMOVS_STD12))
        .addReg(SrcReg, KillFlag)
        .addFrameIndex(FrameIndex)
        .addImm(0)
        .addMemOperand(MMO)
        .setMIFlag(Flags);
    return;
  }
  unsigned Opc = SH::FPR32RegClass.hasSubClassEq(RC)   ? SH::FMOVS_ST
                 : SH::DR64RegClass.hasSubClassEq(RC)  ? SH::FSTORE_D
                 : SH::FPULCRegClass.hasSubClassEq(RC) ? SH::FPUL_STORE
                                                       : 0;
  assert(Opc && "cannot spill this register class");
  BuildMI(MBB, MI, DL, get(Opc))
      .addReg(SrcReg, KillFlag)
      .addFrameIndex(FrameIndex)
      .addMemOperand(MMO)
      .setMIFlag(Flags);
}

/// Load a register from a stack slot.
void SuperHInstrInfo::loadRegFromStackSlot(MachineBasicBlock &MBB,
                                           MachineBasicBlock::iterator MI,
                                           Register DestReg, int FrameIndex,
                                           const TargetRegisterClass *RC,
                                           Register VReg, unsigned SubReg,
                                           MachineInstr::MIFlag Flags) const {
  DebugLoc DL = MI != MBB.end() ? MI->getDebugLoc() : DebugLoc();
  MachineFunction &MF = *MBB.getParent();
  MachineFrameInfo &MFI = MF.getFrameInfo();
  MachineMemOperand *MMO = MF.getMachineMemOperand(
      MachinePointerInfo::getFixedStack(MF, FrameIndex),
      MachineMemOperand::MOLoad, MFI.getObjectSize(FrameIndex),
      MFI.getObjectAlign(FrameIndex));

  // SHmedia: ld.q.
  if (STI.inSHmedia()) {
    assert(SH::SMGPRRegClass.hasSubClassEq(RC) &&
           "cannot reload this SHmedia register class");
    BuildMI(MBB, MI, DL, get(SH::SM_LD_Q), DestReg)
        .addFrameIndex(FrameIndex)
        .addImm(0)
        .addMemOperand(MMO)
        .setMIFlag(Flags);
    return;
  }

  if (SH::GPRRegClass.hasSubClassEq(RC)) {
    BuildMI(MBB, MI, DL, get(SH::MOVL_LDD), DestReg)
        .addFrameIndex(FrameIndex)
        .addImm(0)
        .addMemOperand(MMO)
        .setMIFlag(Flags);
    return;
  }
  if (SH::FPR32RegClass.hasSubClassEq(RC) &&
      MF.getSubtarget<SuperHSubtarget>().hasSH2A()) {
    BuildMI(MBB, MI, DL, get(SH::FMOVS_LDD12), DestReg)
        .addFrameIndex(FrameIndex)
        .addImm(0)
        .addMemOperand(MMO)
        .setMIFlag(Flags);
    return;
  }
  unsigned Opc = SH::FPR32RegClass.hasSubClassEq(RC)   ? SH::FMOVS_LD
                 : SH::DR64RegClass.hasSubClassEq(RC)  ? SH::FLOAD_D
                 : SH::FPULCRegClass.hasSubClassEq(RC) ? SH::FPUL_LOAD
                                                       : 0;
  assert(Opc && "cannot reload this register class");
  BuildMI(MBB, MI, DL, get(Opc), DestReg)
      .addFrameIndex(FrameIndex)
      .addMemOperand(MMO)
      .setMIFlag(Flags);
}

/// Return the register that MI loads from a stack slot, or 0.
Register SuperHInstrInfo::isLoadFromStackSlot(const MachineInstr &MI,
                                              int &FrameIndex) const {
  switch (MI.getOpcode()) {
  case SH::MOVL_LDD:
  case SH::MOVL_LDD12:
  case SH::FMOVS_LDD12:
  case SH::SM_LD_Q:
    if (MI.getOperand(1).isFI() && MI.getOperand(2).isImm() &&
        MI.getOperand(2).getImm() == 0) {
      FrameIndex = MI.getOperand(1).getIndex();
      return MI.getOperand(0).getReg();
    }
    return Register();
  case SH::FMOVS_LD:
  case SH::FLOAD_D:
  case SH::FPUL_LOAD:
    if (MI.getOperand(1).isFI()) {
      FrameIndex = MI.getOperand(1).getIndex();
      return MI.getOperand(0).getReg();
    }
    return Register();
  default:
    return Register();
  }
}

/// Return the register that MI stores to a stack slot, or 0.
Register SuperHInstrInfo::isStoreToStackSlot(const MachineInstr &MI,
                                             int &FrameIndex) const {
  switch (MI.getOpcode()) {
  case SH::SM_ST_Q:
    // st.q: the base, the displacement, then the stored register.
    if (MI.getOperand(0).isFI() && MI.getOperand(1).isImm() &&
        MI.getOperand(1).getImm() == 0) {
      FrameIndex = MI.getOperand(0).getIndex();
      return MI.getOperand(2).getReg();
    }
    return Register();
  case SH::MOVL_STD:
  case SH::MOVL_STD12:
  case SH::FMOVS_STD12:
    if (MI.getOperand(1).isFI() && MI.getOperand(2).isImm() &&
        MI.getOperand(2).getImm() == 0) {
      FrameIndex = MI.getOperand(1).getIndex();
      return MI.getOperand(0).getReg();
    }
    return Register();
  case SH::FMOVS_ST:
  case SH::FSTORE_D:
  case SH::FPUL_STORE:
    if (MI.getOperand(1).isFI()) {
      FrameIndex = MI.getOperand(1).getIndex();
      return MI.getOperand(0).getReg();
    }
    return Register();
  default:
    return Register();
  }
}

/// Return true if Opc is a conditional branch: bt, bf, or an SHmedia
/// branch pseudo instruction.
static bool isCondBranch(unsigned Opc) {
  return Opc == SH::BT || Opc == SH::BF || Opc == SH::SM_BCC ||
         Opc == SH::SM_BCCI;
}

/// Return true if Opc is an unconditional direct branch.
static bool isUncondBranch(unsigned Opc) {
  return Opc == SH::BRA || Opc == SH::SM_BR;
}

/// Return the target block of a direct branch: the last operand.
static MachineBasicBlock *getBranchTarget(const MachineInstr &MI) {
  return MI.getOperand(MI.getNumExplicitOperands() - 1).getMBB();
}

/// Read the branches at the end of MBB.
bool SuperHInstrInfo::analyzeBranch(MachineBasicBlock &MBB,
                                    MachineBasicBlock *&TBB,
                                    MachineBasicBlock *&FBB,
                                    SmallVectorImpl<MachineOperand> &Cond,
                                    bool AllowModify) const {
  TBB = FBB = nullptr;
  Cond.clear();
  MachineBasicBlock::iterator I = MBB.end();
  while (I != MBB.begin()) {
    --I;
    if (I->isDebugInstr())
      continue;
    if (!isUnpredicatedTerminator(*I))
      break;
    if (!I->isBranch() || I->isIndirectBranch())
      return true;
    unsigned Opc = I->getOpcode();
    if (isUncondBranch(Opc)) {
      if (!AllowModify) {
        TBB = getBranchTarget(*I);
        // Anything after the branch is dead; keep going to see a
        // conditional branch before it.
        Cond.clear();
        FBB = nullptr;
        continue;
      }
      // Remove the instructions after the unconditional branch.
      while (std::next(I) != MBB.end())
        std::next(I)->eraseFromParent();
      Cond.clear();
      FBB = nullptr;
      if (MBB.isLayoutSuccessor(getBranchTarget(*I))) {
        TBB = nullptr;
        I->eraseFromParent();
        I = MBB.end();
        continue;
      }
      TBB = getBranchTarget(*I);
      continue;
    }
    if (isCondBranch(Opc)) {
      if (!Cond.empty())
        return true; // Two conditional branches.
      FBB = TBB;
      TBB = getBranchTarget(*I);
      Cond.push_back(MachineOperand::CreateImm(Opc));
      // An SHmedia branch: the condition and the compare operands.
      for (unsigned K = 0, E = I->getNumExplicitOperands() - 1; K != E; ++K) {
        MachineOperand MO = I->getOperand(K);
        if (MO.isReg())
          MO.setIsKill(false);
        Cond.push_back(MO);
      }
      continue;
    }
    return true;
  }
  return false;
}

/// Remove the branches at the end of MBB.
unsigned SuperHInstrInfo::removeBranch(MachineBasicBlock &MBB,
                                       int *BytesRemoved) const {
  unsigned Count = 0;
  int Bytes = 0;
  MachineBasicBlock::iterator I = MBB.end();
  while (I != MBB.begin()) {
    --I;
    if (I->isDebugInstr())
      continue;
    if (!isUncondBranch(I->getOpcode()) && !isCondBranch(I->getOpcode()))
      break;
    Bytes += getInstSizeInBytes(*I);
    I->eraseFromParent();
    I = MBB.end();
    ++Count;
  }
  if (BytesRemoved)
    *BytesRemoved = Bytes;
  return Count;
}

/// Insert a conditional branch, an unconditional branch, or both.
unsigned SuperHInstrInfo::insertBranch(
    MachineBasicBlock &MBB, MachineBasicBlock *TBB, MachineBasicBlock *FBB,
    ArrayRef<MachineOperand> Cond, const DebugLoc &DL, int *BytesAdded) const {
  assert(TBB && "insertBranch must not be told to insert a fallthrough");
  int Bytes = 0;
  unsigned Count = 0;
  const unsigned BrOpc = STI.inSHmedia() ? SH::SM_BR : SH::BRA;
  if (Cond.empty()) {
    MachineInstr &MI = *BuildMI(&MBB, DL, get(BrOpc)).addMBB(TBB);
    Bytes += getInstSizeInBytes(MI);
    ++Count;
  } else {
    // The opcode, then the SHmedia condition and compare operands.
    MachineInstrBuilder MIB = BuildMI(&MBB, DL, get(Cond[0].getImm()));
    for (const MachineOperand &MO : Cond.drop_front())
      MIB.add(MO);
    MachineInstr &MI = *MIB.addMBB(TBB);
    Bytes += getInstSizeInBytes(MI);
    ++Count;
    if (FBB) {
      MachineInstr &MI2 = *BuildMI(&MBB, DL, get(BrOpc)).addMBB(FBB);
      Bytes += getInstSizeInBytes(MI2);
      ++Count;
    }
  }
  if (BytesAdded)
    *BytesAdded = Bytes;
  return Count;
}

/// Swap BT and BF.
bool SuperHInstrInfo::reverseBranchCondition(
    SmallVectorImpl<MachineOperand> &Cond) const {
  if (Cond.size() == 1) {
    Cond[0].setImm(Cond[0].getImm() == SH::BT ? SH::BF : SH::BT);
    return false;
  }
  // SHmedia: {opcode, condition, a, b}. The opposite of a > b is b >= a.
  assert(Cond.size() == 4 && "invalid SHmedia branch condition");
  using namespace SHmedia;
  switch (Cond[1].getImm()) {
  case CondEQ:
    Cond[1].setImm(CondNE);
    return false;
  case CondNE:
    Cond[1].setImm(CondEQ);
    return false;
  case CondGT:
    Cond[1].setImm(CondGE);
    break;
  case CondGE:
    Cond[1].setImm(CondGT);
    break;
  case CondGTU:
    Cond[1].setImm(CondGEU);
    break;
  case CondGEU:
    Cond[1].setImm(CondGTU);
    break;
  default:
    return true;
  }
  std::swap(Cond[2], Cond[3]);
  return false;
}

/// Return the size of an instruction in bytes. For the first instruction
/// of a bundle (a delayed branch and its slot instruction, without a BUNDLE
/// header), return the size of the whole bundle, as the asm printer does.
unsigned SuperHInstrInfo::getInstSizeInBytes(const MachineInstr &MI) const {
  if (MI.isBundle() || (MI.isBundledWithSucc() && !MI.isBundledWithPred())) {
    unsigned Size = MI.isBundle() ? 0 : getSingleInstSize(MI);
    MachineBasicBlock::const_instr_iterator I = MI.getIterator();
    MachineBasicBlock::const_instr_iterator E = MI.getParent()->instr_end();
    while (++I != E && I->isBundledWithPred())
      Size += getSingleInstSize(*I);
    return Size;
  }
  return getSingleInstSize(MI);
}

/// Return the size of one instruction in bytes, without the other
/// instructions of its bundle.
unsigned SuperHInstrInfo::getSingleInstSize(const MachineInstr &MI) const {
  if (MI.isInlineAsm()) {
    const MachineFunction &MF = *MI.getParent()->getParent();
    return getInlineAsmLength(MI.getOperand(0).getSymbolName(),
                              MF.getTarget().getMCAsmInfo());
  }
  switch (MI.getOpcode()) {
  case SH::CONSTPOOL_ENTRY:
    return MI.getOperand(2).getImm();
  case SH::MOVi32:
  case SH::FRAMEADDR:
  case SH::FPUL_LOAD:
  case SH::FPUL_STORE:
    return 4;
  case SH::FLOAD_D:
  case SH::FSTORE_D:
    return 6;
  case SH::FPSCR_TOGGLE_PR:
    return 10;
  default:
    break;
  }
  const MCInstrDesc &Desc = MI.getDesc();
  if (Desc.isPseudo() && Desc.getSize() == 0)
    return 0;
  unsigned Size = Desc.getSize();
  // An empty delay slot will hold a nop.
  if (Desc.hasDelaySlot() && !MI.isBundledWithSucc())
    Size += 2;
  return Size;
}

/// Put the constant Imm in Reg.
void SuperHInstrInfo::loadImmediate(MachineBasicBlock &MBB,
                                    MachineBasicBlock::iterator MI,
                                    const DebugLoc &DL, Register Reg,
                                    int64_t Imm,
                                    MachineInstr::MIFlag Flag) const {
  if (isInt<8>(Imm)) {
    BuildMI(MBB, MI, DL, get(SH::MOVri), Reg).addImm(Imm).setMIFlag(Flag);
    return;
  }
  BuildMI(MBB, MI, DL, get(SH::MOVi32), Reg)
      .addImm(SignExtend64<32>(Imm))
      .setMIFlag(Flag);
}

/// Put the address of the external symbol Sym in Reg with mov.l from the
/// constant pool.
void SuperHInstrInfo::loadSymbolAddress(MachineBasicBlock &MBB,
                                        MachineBasicBlock::iterator MI,
                                        const DebugLoc &DL, Register Reg,
                                        StringRef Sym,
                                        MachineInstr::MIFlag Flag) const {
  MachineFunction &MF = *MBB.getParent();
  auto *CPV =
      SuperHConstantPoolValue::createSymbol(MF.getFunction().getContext(), Sym);
  unsigned CPI = MF.getConstantPool()->getConstantPoolIndex(CPV, Align(4));
  BuildMI(MBB, MI, DL, get(SH::MOVL_PC), Reg)
      .addConstantPoolIndex(CPI)
      .setMIFlag(Flag);
}

/// Set Dst to Base + Offset.
void SuperHInstrInfo::addFrameOffset(MachineBasicBlock &MBB,
                                     MachineBasicBlock::iterator MI,
                                     const DebugLoc &DL, Register Dst,
                                     Register Base, int64_t Offset) const {
  if (isInt<8>(Offset) || Offset == 0) {
    BuildMI(MBB, MI, DL, get(SH::MOVrr), Dst).addReg(Base);
    if (Offset != 0)
      BuildMI(MBB, MI, DL, get(SH::ADDri), Dst).addReg(Dst).addImm(Offset);
    return;
  }
  loadImmediate(MBB, MI, DL, Dst, Offset);
  BuildMI(MBB, MI, DL, get(SH::ADDrr), Dst).addReg(Dst).addReg(Base);
}

/// Push Reg on the stack.
void SuperHInstrInfo::pushRegister(MachineBasicBlock &MBB,
                                   MachineBasicBlock::iterator MI,
                                   const DebugLoc &DL, MCRegister Reg) const {
  auto F = MachineInstr::FrameSetup;
  if (SH::GPRRegClass.contains(Reg)) {
    BuildMI(MBB, MI, DL, get(SH::MOVL_STM), SH::R15)
        .addReg(Reg, RegState::Kill)
        .addReg(SH::R15)
        .setMIFlag(F);
  } else if (SH::FPR32RegClass.contains(Reg)) {
    BuildMI(MBB, MI, DL, get(SH::FMOVS_STM), SH::R15)
        .addReg(Reg, RegState::Kill)
        .addReg(SH::R15)
        .setMIFlag(F);
  } else if (Reg == SH::FPUL) {
    BuildMI(MBB, MI, DL, get(SH::STS_FPUL_STM), SH::R15)
        .addReg(Reg, RegState::Kill)
        .addReg(SH::R15)
        .setMIFlag(F);
  } else {
    unsigned Opc = Reg == SH::PR     ? SH::PR_STM
                   : Reg == SH::MACH ? SH::MACH_STM
                   : Reg == SH::MACL ? SH::MACL_STM
                                     : 0;
    assert(Opc && "cannot push this register");
    BuildMI(MBB, MI, DL, get(Opc), SH::R15).addReg(SH::R15).setMIFlag(F);
  }
}

/// Pop Reg from the stack.
void SuperHInstrInfo::popRegister(MachineBasicBlock &MBB,
                                  MachineBasicBlock::iterator MI,
                                  const DebugLoc &DL, MCRegister Reg) const {
  auto F = MachineInstr::FrameDestroy;
  if (SH::GPRRegClass.contains(Reg)) {
    BuildMI(MBB, MI, DL, get(SH::MOVL_LDP), Reg)
        .addReg(SH::R15, RegState::Define)
        .addReg(SH::R15)
        .setMIFlag(F);
  } else if (SH::FPR32RegClass.contains(Reg)) {
    BuildMI(MBB, MI, DL, get(SH::FMOVS_LDP), Reg)
        .addReg(SH::R15, RegState::Define)
        .addReg(SH::R15)
        .setMIFlag(F);
  } else if (Reg == SH::FPUL) {
    BuildMI(MBB, MI, DL, get(SH::LDS_FPUL_LDP), Reg)
        .addReg(SH::R15, RegState::Define)
        .addReg(SH::R15)
        .setMIFlag(F);
  } else {
    unsigned Opc = Reg == SH::PR     ? SH::PR_LDP
                   : Reg == SH::MACH ? SH::MACH_LDP
                   : Reg == SH::MACL ? SH::MACL_LDP
                                     : 0;
    assert(Opc && "cannot pop this register");
    BuildMI(MBB, MI, DL, get(Opc), SH::R15).addReg(SH::R15).setMIFlag(F);
  }
}

/// Expand the pseudo instructions after register allocation.
bool SuperHInstrInfo::expandPostRAPseudo(MachineInstr &MI) const {
  switch (MI.getOpcode()) {
  case SH::MOVi32:
    expandMOVi32(MI);
    return true;
  case SH::FLOAD_D:
  case SH::FSTORE_D:
  case SH::FPUL_LOAD:
  case SH::FPUL_STORE:
    expandMemPseudo(MI);
    return true;
  case SH::FPSCR_TOGGLE_PR:
    expandTogglePR(MI);
    return true;
  default:
    return false;
  }
}

/// Expand MOVi32. The two-instruction forms do not change T. On the SH-2A,
/// movi20 and movi20s take the place of the two-instruction forms and of
/// many constant pool loads.
void SuperHInstrInfo::expandMOVi32(MachineInstr &MI) const {
  MachineBasicBlock &MBB = *MI.getParent();
  MachineFunction &MF = *MBB.getParent();
  DebugLoc DL = MI.getDebugLoc();
  Register Rd = MI.getOperand(0).getReg();
  int32_t V = static_cast<int32_t>(MI.getOperand(1).getImm());
  auto Mov = [&](int64_t C) {
    BuildMI(MBB, MI, DL, get(SH::MOVri), Rd).addImm(C);
  };
  auto Op1 = [&](unsigned Opc) {
    BuildMI(MBB, MI, DL, get(Opc), Rd).addReg(Rd, RegState::Kill);
  };

  const bool SH2A = MF.getSubtarget<SuperHSubtarget>().hasSH2A();
  if (isInt<8>(V)) {
    Mov(V);
  } else if (SH2A && isInt<20>(V)) {
    // One 32-bit instruction is better than two 16-bit instructions.
    BuildMI(MBB, MI, DL, get(SH::MOVI20), Rd).addImm(V);
  } else if (SH2A && isShiftedInt<20, 8>(V)) {
    BuildMI(MBB, MI, DL, get(SH::MOVI20S), Rd).addImm(V);
  } else if (V >= 128 && V <= 255) {
    Mov(V - 256);
    Op1(SH::EXTUB);
  } else if (V >= 0xff80 && V <= 0xffff) {
    Mov(V - 0x10000);
    Op1(SH::EXTUW);
  } else if (isInt<8>(~V)) {
    Mov(~V);
    Op1(SH::NOT);
  } else if ((V & 0xff) == 0 && isInt<8>(V >> 8) && (V >> 8 << 8) == V) {
    Mov(V >> 8);
    Op1(SH::SHLL8);
  } else if ((V & 0xffff) == 0 && isInt<8>(V >> 16) && (V >> 16 << 16) == V) {
    Mov(V >> 16);
    Op1(SH::SHLL16);
  } else if ((V & 3) == 0 && isInt<8>(V >> 2) && (V >> 2 << 2) == V) {
    Mov(V >> 2);
    Op1(SH::SHLL2);
  } else {
    // A load from the constant pool: mov.w for 16-bit values, else mov.l.
    LLVMContext &Ctx = MF.getFunction().getContext();
    MachineConstantPool *MCP = MF.getConstantPool();
    bool Short = isInt<16>(V);
    Type *Ty = Short ? Type::getInt16Ty(Ctx) : Type::getInt32Ty(Ctx);
    unsigned CPI = MCP->getConstantPoolIndex(ConstantInt::get(Ty, V, true),
                                             Align(Short ? 2 : 4));
    BuildMI(MBB, MI, DL, get(Short ? SH::MOVW_PC : SH::MOVL_PC), Rd)
        .addConstantPoolIndex(CPI);
  }
  MI.eraseFromParent();
}

/// Expand the 64-bit floating-point loads and stores, and the spills of
/// FPUL. They use @rn+ and @-rn, and give the address register back its
/// value (unless the instruction kills it).
void SuperHInstrInfo::expandMemPseudo(MachineInstr &MI) const {
  MachineBasicBlock &MBB = *MI.getParent();
  DebugLoc DL = MI.getDebugLoc();
  MachineOperand &AddrMO = MI.getOperand(1);
  Register A = AddrMO.getReg();
  bool AddrKilled = AddrMO.isKill() && A != SH::R15;
  Register V = MI.getOperand(0).getReg();
  auto AddImm = [&](int64_t N) {
    BuildMI(MBB, MI, DL, get(SH::ADDri), A).addReg(A).addImm(N);
  };

  switch (MI.getOpcode()) {
  case SH::FLOAD_D:
  case SH::FSTORE_D: {
    // drN: frN is the high word, frN+1 the low word. In memory, the low
    // word is first in little-endian mode.
    Register Hi = RI.getSubReg(V, SH::sub_fhi);
    Register Lo = RI.getSubReg(V, SH::sub_flo);
    Register First = STI.isLittleEndian() ? Lo : Hi;
    Register Second = STI.isLittleEndian() ? Hi : Lo;
    if (MI.getOpcode() == SH::FLOAD_D) {
      BuildMI(MBB, MI, DL, get(SH::FMOVS_LDP), First)
          .addReg(A, RegState::Define)
          .addReg(A);
      BuildMI(MBB, MI, DL, get(SH::FMOVS_LD), Second).addReg(A);
      if (!AddrKilled)
        AddImm(-4);
    } else {
      bool Kill = MI.getOperand(0).isKill();
      AddImm(8);
      BuildMI(MBB, MI, DL, get(SH::FMOVS_STM), A)
          .addReg(Second, getKillRegState(Kill))
          .addReg(A);
      BuildMI(MBB, MI, DL, get(SH::FMOVS_STM), A)
          .addReg(First, getKillRegState(Kill))
          .addReg(A);
    }
    break;
  }
  case SH::FPUL_LOAD:
    BuildMI(MBB, MI, DL, get(SH::LDS_FPUL_LDP), SH::FPUL)
        .addReg(A, RegState::Define)
        .addReg(A);
    if (!AddrKilled)
      AddImm(-4);
    break;
  case SH::FPUL_STORE:
    AddImm(4);
    BuildMI(MBB, MI, DL, get(SH::STS_FPUL_STM), A)
        .addReg(SH::FPUL, getKillRegState(MI.getOperand(0).isKill()))
        .addReg(A);
    break;
  }
  MI.eraseFromParent();
}

/// Expand a change of FPSCR.PR: fpchg on the SH-4A, else
///   sts fpscr,t1; mov #8,t2; shll16 t2; xor t2,t1; lds t1,fpscr
void SuperHInstrInfo::expandTogglePR(MachineInstr &MI) const {
  MachineBasicBlock &MBB = *MI.getParent();
  DebugLoc DL = MI.getDebugLoc();
  if (STI.hasSH4A()) {
    BuildMI(MBB, MI, DL, get(SH::FPCHG));
    MI.eraseFromParent();
    return;
  }
  Register T1 = MI.getOperand(0).getReg();
  Register T2 = MI.getOperand(1).getReg();
  BuildMI(MBB, MI, DL, get(SH::FPSCR_ST), T1);
  BuildMI(MBB, MI, DL, get(SH::MOVri), T2).addImm(8);
  BuildMI(MBB, MI, DL, get(SH::SHLL16), T2).addReg(T2, RegState::Kill);
  BuildMI(MBB, MI, DL, get(SH::XORrr), T1)
      .addReg(T1, RegState::Kill)
      .addReg(T2, RegState::Kill);
  BuildMI(MBB, MI, DL, get(SH::FPSCR_LD)).addReg(T1, RegState::Kill);
  MI.eraseFromParent();
}

/// cmp/eq #imm,r0 is a compare of r0 with an immediate. Before register
/// allocation, r0 is a copy of a virtual register just before the compare:
/// SrcReg is that virtual register. The other compares are not analyzed.
bool SuperHInstrInfo::analyzeCompare(const MachineInstr &MI, Register &SrcReg,
                                     Register &SrcReg2, int64_t &Mask,
                                     int64_t &Value) const {
  if (MI.getOpcode() != SH::CMPEQri || !MI.getOperand(1).isImm())
    return false;
  SrcReg = MI.getOperand(0).getReg();
  const MachineBasicBlock &MBB = *MI.getParent();
  if (SrcReg.isPhysical() && MI.getIterator() != MBB.begin()) {
    const MachineInstr &Copy = *std::prev(MI.getIterator());
    if (Copy.isCopy() && Copy.getOperand(0).getReg() == SrcReg &&
        Copy.getOperand(1).getReg().isVirtual())
      SrcReg = Copy.getOperand(1).getReg();
  }
  SrcReg2 = Register();
  Mask = ~0;
  Value = MI.getOperand(1).getImm();
  return true;
}

/// Remove "cmp/eq #1,r0" when r0 is a copy of a "movt" in the same block and
/// no instruction between the movt and the compare changes T. Then T after
/// the compare is the T that movt read. The copy and the movt become dead,
/// and the dead instruction pass removes them.
bool SuperHInstrInfo::optimizeCompareInstr(
    MachineInstr &CmpInstr, Register SrcReg, Register SrcReg2, int64_t Mask,
    int64_t Value, const MachineRegisterInfo *MRI) const {
  if (Value != 1 || !SrcReg.isVirtual() || !MRI->hasOneNonDBGUse(SrcReg))
    return false;
  MachineBasicBlock &MBB = *CmpInstr.getParent();
  MachineInstr *Def = MRI->getVRegDef(SrcReg);
  if (!Def || Def->getOpcode() != SH::MOVT || Def->getParent() != &MBB)
    return false;
  const TargetRegisterInfo *TRI = MRI->getTargetRegisterInfo();
  for (MachineBasicBlock::iterator J = std::next(Def->getIterator());
       J != CmpInstr.getIterator(); ++J)
    if (J->modifiesRegister(SH::T, TRI))
      return false;
  CmpInstr.eraseFromParent();
  return true;
}
