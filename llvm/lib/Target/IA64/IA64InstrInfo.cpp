//===- IA64InstrInfo.cpp - IA64 Instruction Information -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file contains the IA64 implementation of the TargetInstrInfo class.
//
//===----------------------------------------------------------------------===//

#include "IA64InstrInfo.h"
#include "IA64RotatingExpander.h"
#include "IA64Subtarget.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "llvm/CodeGen/LiveIntervals.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachinePipeliner.h"
#include "llvm/CodeGen/ModuloSchedule.h"

using namespace llvm;

#define GET_INSTRINFO_CTOR_DTOR
#include "IA64GenInstrInfo.inc"

// Pin the vtable to this translation unit.
void IA64InstrInfo::anchor() {}

IA64InstrInfo::IA64InstrInfo(const IA64Subtarget &ST)
    : IA64GenInstrInfo(ST, RI, IA64::ADJUSTCALLSTACKDOWN,
                       IA64::ADJUSTCALLSTACKUP),
      RI() {}

void IA64InstrInfo::copyPhysReg(MachineBasicBlock &MBB,
                                MachineBasicBlock::iterator I,
                                const DebugLoc &DL, Register DestReg,
                                Register SrcReg, bool KillSrc,
                                bool /*RenamableDest*/,
                                bool /*RenamableSrc*/) const {
  if (IA64::PRRegClass.contains(DestReg)) {
    if (IA64::PRRegClass.contains(SrcReg)) {
      // Predicate -> predicate: (SrcReg) DestReg = cmp.eq.unc(r0, r0). The .unc
      // form writes DestReg in both cases (1 when SrcReg holds, else 0).
      BuildMI(MBB, I, DL, get(IA64::PCMPEQUNC), DestReg)
          .addReg(IA64::r0)
          .addReg(IA64::r0)
          .addReg(SrcReg, getKillRegState(KillSrc));
    } else {
      // General register -> predicate: DestReg = (SrcReg != 0), the inverse of
      // the GR<-PR copy below. There is no 'mov PR = GR'.
      BuildMI(MBB, I, DL, get(IA64::CMPNE), DestReg)
          .addReg(SrcReg, getKillRegState(KillSrc))
          .addReg(IA64::r0);
    }
    return;
  }

  if (IA64::ARRegClass.contains(DestReg)) {
    // Restoring ar.pfs from a general register: 'mov ar.pfs = rN'. ar.pfs is
    // in its own register class, so the generic GR MOV below cannot name it.
    BuildMI(MBB, I, DL, get(IA64::MOV_TO_AR_PFS), DestReg)
        .addReg(SrcReg, getKillRegState(KillSrc));
    return;
  }

  if (IA64::BRRegClass.contains(DestReg)) {
    // Loading a branch register (b6) for an indirect call: 'mov b6 = rN'. Like
    // ar.pfs, b6 is in its own class, so the generic GR MOV below cannot name
    // it.
    BuildMI(MBB, I, DL, get(IA64::MOV_TO_BR), DestReg)
        .addReg(SrcReg, getKillRegState(KillSrc));
    return;
  }

  if (IA64::GRRegClass.contains(DestReg) && IA64::PRRegClass.contains(SrcReg)) {
    // Reading a predicate into a general register: materialize its 0/1 boolean
    // value (there is no 'mov GR = PR'). DestReg = 0 ;; (SrcReg) DestReg = 1 --
    // the same zext-PR sequence used in the td. The tied TPCADDS adds 1 only
    // when the predicate holds.
    BuildMI(MBB, I, DL, get(IA64::ADDS), DestReg).addReg(IA64::r0).addImm(0);
    BuildMI(MBB, I, DL, get(IA64::TPCADDS), DestReg)
        .addReg(DestReg)
        .addImm(1)
        .addReg(SrcReg, getKillRegState(KillSrc));
    return;
  }

  // FP to FP: 'mov fD = fS', an fmerge.s on the F unit.
  if (IA64::FPRegClass.contains(DestReg) && IA64::FPRegClass.contains(SrcReg)) {
    BuildMI(MBB, I, DL, get(IA64::FMOV), DestReg)
        .addReg(SrcReg, getKillRegState(KillSrc));
    return;
  }

  // Otherwise general register to general register.
  BuildMI(MBB, I, DL, get(IA64::MOV), DestReg)
      .addReg(SrcReg, getKillRegState(KillSrc));
}

void IA64InstrInfo::storeRegToStackSlot(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator MI, Register SrcReg,
    bool isKill, int FrameIdx, const TargetRegisterClass *RC, Register /*VReg*/,
    MachineInstr::MIFlag /*Flags*/) const {
  DebugLoc DL;
  if (MI != MBB.end())
    DL = MI->getDebugLoc();

  if (IA64::FPRegClass.hasSubClassEq(RC) || RC == &IA64::FPVRegClass) {
    BuildMI(MBB, MI, DL, get(IA64::STF_SPILL))
        .addFrameIndex(FrameIdx)
        .addReg(SrcReg, getKillRegState(isKill));
  } else if (IA64::GRRegClass.hasSubClassEq(RC) || RC == &IA64::GRVRegClass) {
    // GR or a GR sub-class (e.g. GR03, the restricted r0-r3 ADDL-addend class):
    // any of them spills with a plain 8-byte store.
    BuildMI(MBB, MI, DL, get(IA64::ST8))
        .addFrameIndex(FrameIdx)
        .addReg(SrcReg, getKillRegState(isKill));
  } else if (RC == &IA64::PRRegClass) {
    // Store of predicate onto the stack uses IA64::r2 as a temporary register.
    // First we load 0:
    BuildMI(MBB, MI, DL, get(IA64::MOV), IA64::r2).addReg(IA64::r0);
    // Then conditionally add 1:
    BuildMI(MBB, MI, DL, get(IA64::CADDIMM22), IA64::r2)
        .addReg(IA64::r2)
        .addImm(1)
        .addReg(SrcReg, getKillRegState(isKill));
    // And then store it to the stack:
    BuildMI(MBB, MI, DL, get(IA64::ST8))
        .addFrameIndex(FrameIdx)
        .addReg(IA64::r2);
  } else {
    llvm_unreachable("sorry, I don't know how to store this sort of reg "
                     "in the stack");
  }
}

void IA64InstrInfo::loadRegFromStackSlot(MachineBasicBlock &MBB,
                                         MachineBasicBlock::iterator MI,
                                         Register DestReg, int FrameIdx,
                                         const TargetRegisterClass *RC,
                                         Register /*VReg*/, unsigned /*SubReg*/,
                                         MachineInstr::MIFlag /*Flags*/) const {
  DebugLoc DL;
  if (MI != MBB.end())
    DL = MI->getDebugLoc();

  if (IA64::FPRegClass.hasSubClassEq(RC) || RC == &IA64::FPVRegClass) {
    BuildMI(MBB, MI, DL, get(IA64::LDF_FILL), DestReg).addFrameIndex(FrameIdx);
  } else if (IA64::GRRegClass.hasSubClassEq(RC) || RC == &IA64::GRVRegClass) {
    // GR or a GR sub-class (e.g. GR03): reload with a plain 8-byte load.
    BuildMI(MBB, MI, DL, get(IA64::LD8), DestReg).addFrameIndex(FrameIdx);
  } else if (RC == &IA64::PRRegClass) {
    // Load of predicate from the stack uses IA64::r2 as a temporary register.
    // First we load a byte from the stack into r2.
    BuildMI(MBB, MI, DL, get(IA64::LD8), IA64::r2).addFrameIndex(FrameIdx);
    // Then we compare it to zero.
    BuildMI(MBB, MI, DL, get(IA64::CMPNE), DestReg)
        .addReg(IA64::r2)
        .addReg(IA64::r0);
  } else {
    llvm_unreachable("sorry, I don't know how to load this sort of reg "
                     "from the stack");
  }
}

/// True if \p Opc is an unconditional direct branch: '(p0) br.cond TBB' or
/// '(p0) brl.cond TBB'. Operand 0 is the target block.
static bool isUncondBranchOpcode(unsigned Opc) {
  return Opc == IA64::BR_NOTCALL || Opc == IA64::BRL_NOTCALL;
}

/// True if \p Opc is a branch on ar.lc: 'br.cloop TBB', 'br.cexit TBB' or
/// 'br.ctop TBB'.
static bool isLoopBranchOpcode(unsigned Opc) {
  return Opc == IA64::BR_CLOOP || Opc == IA64::BR_CEXIT || Opc == IA64::BR_CTOP;
}

/// True if \p Opc is a conditional direct branch: '($qp) br.cond TBB',
/// '($qp) brl.cond TBB', 'br.cloop TBB' or 'br.cexit TBB'.
static bool isCondBranchOpcode(unsigned Opc) {
  return Opc == IA64::BRCOND_NOTCALL || Opc == IA64::BRLCOND_NOTCALL ||
         isLoopBranchOpcode(Opc);
}

/// Return the compare that sets the complement of the predicate that
/// compare \p Opc sets, or 0. Each relation has its complement: the FP
/// "not" relations (nlt, nle, ...) are true when the operands are unordered,
/// so they are exact complements of the ordered relations.
static unsigned invertedCompare(unsigned Opc) {
  static constexpr std::pair<unsigned, unsigned> Pairs[] = {
      {IA64::CMPEQ, IA64::CMPNE},       {IA64::CMPGT, IA64::CMPLE},
      {IA64::CMPGE, IA64::CMPLT},       {IA64::CMPGTU, IA64::CMPLEU},
      {IA64::CMPGEU, IA64::CMPLTU},     {IA64::FCMPEQ, IA64::FCMPNE},
      {IA64::FCMPGT, IA64::FCMPNGT},    {IA64::FCMPGE, IA64::FCMPNGE},
      {IA64::FCMPLT, IA64::FCMPNLT},    {IA64::FCMPLE, IA64::FCMPNLE},
      {IA64::FCMPORD, IA64::FCMPUNORD}, {IA64::CMPEQI, IA64::CMPNEI},
      {IA64::CMPLTI, IA64::CMPGEI},     {IA64::CMPLTUI, IA64::CMPGEUI}};
  for (auto [A, B] : Pairs) {
    if (Opc == A)
      return B;
    if (Opc == B)
      return A;
  }
  return 0;
}

/// Return the compare in \p MBB that sets predicate \p Pred for the branch
/// \p Br, if the branch can use its complement in its place: the compare
/// has a complement relation, and \p Br is the only reader of \p Pred.
/// Else return null.
static MachineInstr *findInvertibleCompare(MachineBasicBlock &MBB,
                                           MachineInstr &Br, Register Pred) {
  const MachineRegisterInfo &MRI = MBB.getParent()->getRegInfo();
  const TargetRegisterInfo *TRI = MRI.getTargetRegisterInfo();
  if (Pred.isVirtual()) {
    MachineInstr *Def = MRI.getUniqueVRegDef(Pred);
    if (!Def || Def->getParent() != &MBB ||
        !invertedCompare(Def->getOpcode()) || !MRI.hasOneNonDBGUse(Pred))
      return nullptr;
    return Def;
  }
  if (Pred == IA64::p0 || !MRI.tracksLiveness())
    return nullptr;
  for (MachineBasicBlock *Succ : MBB.successors())
    if (Succ->isLiveIn(Pred))
      return nullptr;
  for (MachineBasicBlock::reverse_iterator I = Br.getReverseIterator(),
                                           E = MBB.rend();
       ++I != E;) {
    if (I->isDebugInstr())
      continue;
    if (I->readsRegister(Pred, TRI) || I->isCall())
      return nullptr;
    if (I->modifiesRegister(Pred, TRI))
      return invertedCompare(I->getOpcode()) &&
                     I->getOperand(0).getReg() == Pred
                 ? &*I
                 : nullptr;
  }
  return nullptr;
}

/// Get the target and the condition of a conditional branch. The condition
/// of br.cond is its qualifying predicate register (operand 0; the target is
/// operand 1). If the compare that sets the predicate can be inverted (see
/// findInvertibleCompare), an immediate follows: 0, or 1 when the condition
/// is reversed. The condition of br.cloop and br.cexit is their opcode as an
/// immediate, because they branch on ar.lc (the target is operand 0).
static void parseCondBranch(MachineBasicBlock &MBB, MachineInstr *LastInst,
                            MachineBasicBlock *&TBB,
                            SmallVectorImpl<MachineOperand> &Cond) {
  if (isLoopBranchOpcode(LastInst->getOpcode())) {
    Cond.push_back(MachineOperand::CreateImm(LastInst->getOpcode()));
    TBB = LastInst->getOperand(0).getMBB();
    return;
  }
  const MachineOperand &Pred = LastInst->getOperand(0);
  Cond.push_back(Pred);
  if (findInvertibleCompare(MBB, *LastInst, Pred.getReg()))
    Cond.push_back(MachineOperand::CreateImm(0));
  TBB = LastInst->getOperand(1).getMBB();
}

bool IA64InstrInfo::analyzeBranch(MachineBasicBlock &MBB,
                                  MachineBasicBlock *&TBB,
                                  MachineBasicBlock *&FBB,
                                  SmallVectorImpl<MachineOperand> &Cond,
                                  bool AllowModify) const {
  MachineBasicBlock::iterator I = MBB.getLastNonDebugInstr();
  if (I == MBB.end())
    return false; // empty block, falls through

  if (!isUnpredicatedTerminator(*I))
    return false; // last instruction isn't a terminator, falls through

  MachineInstr *LastInst = &*I;
  unsigned LastOpc = LastInst->getOpcode();

  // Just one terminator.
  if (I == MBB.begin() || !isUnpredicatedTerminator(*--I)) {
    if (isUncondBranchOpcode(LastOpc)) {
      TBB = LastInst->getOperand(0).getMBB();
      return false;
    }
    if (isCondBranchOpcode(LastOpc)) {
      parseCondBranch(MBB, LastInst, TBB,
                      Cond); // ends with fall-through cond branch
      return false;
    }
    return true; // some other terminator (e.g. indirect branch): can't analyze
  }

  MachineInstr *SecondLastInst = &*I;
  unsigned SecondLastOpc = SecondLastInst->getOpcode();

  // If the block ends with two or more unconditional branches, the trailing
  // ones are dead; drop them when allowed.
  if (AllowModify && isUncondBranchOpcode(LastOpc)) {
    while (isUncondBranchOpcode(SecondLastOpc)) {
      LastInst->eraseFromParent();
      LastInst = SecondLastInst;
      LastOpc = LastInst->getOpcode();
      if (I == MBB.begin() || !isUnpredicatedTerminator(*--I)) {
        TBB = LastInst->getOperand(0).getMBB();
        return false;
      }
      SecondLastInst = &*I;
      SecondLastOpc = SecondLastInst->getOpcode();
    }
  }

  // Three terminators: bail out.
  if (I != MBB.begin() && isUnpredicatedTerminator(*--I))
    return true;

  // Conditional branch to TBB followed by an unconditional branch to FBB.
  if (isCondBranchOpcode(SecondLastOpc) && isUncondBranchOpcode(LastOpc)) {
    parseCondBranch(MBB, SecondLastInst, TBB, Cond);
    FBB = LastInst->getOperand(0).getMBB();
    return false;
  }

  // Two unconditional branches: the second is unreachable.
  if (isUncondBranchOpcode(SecondLastOpc) && isUncondBranchOpcode(LastOpc)) {
    TBB = SecondLastInst->getOperand(0).getMBB();
    return false;
  }

  return true; // anything else: can't analyze
}

unsigned IA64InstrInfo::removeBranch(MachineBasicBlock &MBB,
                                     int *BytesRemoved) const {
  assert(!BytesRemoved && "code size not handled");
  MachineBasicBlock::iterator I = MBB.end();
  unsigned Count = 0;
  while (I != MBB.begin()) {
    --I;
    if (I->isDebugInstr())
      continue;
    if (!isCondBranchOpcode(I->getOpcode()) &&
        !isUncondBranchOpcode(I->getOpcode()))
      break; // not a branch
    I->eraseFromParent();
    I = MBB.end();
    ++Count;
  }
  return Count;
}

unsigned IA64InstrInfo::insertBranch(
    MachineBasicBlock &MBB, MachineBasicBlock *TBB, MachineBasicBlock *FBB,
    ArrayRef<MachineOperand> Cond, const DebugLoc &DL, int *BytesAdded) const {
  assert(!BytesAdded && "code size not handled");
  assert(TBB && "insertBranch must not be told to insert a fallthrough");
  assert(Cond.size() <= 2 && "IA64 branch condition has at most 2 parts!");

  if (Cond.empty()) {
    // Unconditional branch.
    assert(!FBB && "Unconditional branch with multiple successors!");
    BuildMI(&MBB, DL, get(IA64::BR_NOTCALL)).addMBB(TBB);
    return 1;
  }

  // Conditional branch: 'br.cloop TBB', 'br.cexit TBB' or '($qp) br.cond
  // TBB'.
  if (Cond[0].isImm()) {
    assert(isLoopBranchOpcode(Cond[0].getImm()) && "unknown branch condition");
    if (Cond[0].getImm() == IA64::BR_CEXIT) {
      // "Go to TBB if ar.lc is zero, else decrement ar.lc". br.cexit also
      // rotates the registers and changes ar.ec, so use br.cloop to the
      // other target, and an unconditional branch to TBB.
      MachineBasicBlock *Next = FBB ? FBB : MBB.getNextNode();
      assert(Next && "no block after the prologue");
      BuildMI(&MBB, DL, get(IA64::BR_CLOOP)).addMBB(Next);
      BuildMI(&MBB, DL, get(IA64::BR_NOTCALL)).addMBB(TBB);
      return 2;
    }
    BuildMI(&MBB, DL, get(Cond[0].getImm())).addMBB(TBB);
  } else {
    if (Cond.size() == 2 && Cond[1].getImm()) {
      // A reversed condition: give the compare the complement relation.
      // analyzeBranch found that the branch is its only reader. The old
      // branches are removed, so the compare is the last write of the
      // predicate in the block, with no reader after it.
      Register Pred = Cond[0].getReg();
      MachineInstr *Cmp = nullptr;
      if (Pred.isVirtual()) {
        Cmp = MBB.getParent()->getRegInfo().getUniqueVRegDef(Pred);
      } else {
        for (MachineInstr &I : llvm::reverse(MBB)) {
          if (I.isDebugInstr())
            continue;
          if (I.modifiesRegister(Pred, &RI)) {
            Cmp = &I;
            break;
          }
          if (I.readsRegister(Pred, &RI))
            break;
        }
      }
      if (!Cmp || Cmp->getParent() != &MBB ||
          !invertedCompare(Cmp->getOpcode()))
        report_fatal_error("IA64: cannot reverse a branch condition here");
      Cmp->setDesc(get(invertedCompare(Cmp->getOpcode())));
      // A debug value of the predicate after the compare is now wrong.
      if (Pred.isVirtual())
        for (MachineInstr &DI : llvm::make_early_inc_range(
                 MBB.getParent()->getRegInfo().use_instructions(Pred)))
          if (DI.isDebugValue())
            DI.setDebugValueUndef();
      for (MachineBasicBlock::iterator I = std::next(Cmp->getIterator()),
                                       E = MBB.end();
           I != E; ++I)
        if (I->isDebugValue() && I->readsRegister(Pred, &RI))
          I->setDebugValueUndef();
    }
    BuildMI(&MBB, DL, get(IA64::BRCOND_NOTCALL)).add(Cond[0]).addMBB(TBB);
  }
  if (!FBB)
    return 1;

  // Two-way branch: append the unconditional branch to the false target.
  BuildMI(&MBB, DL, get(IA64::BR_NOTCALL)).addMBB(FBB);
  return 2;
}

bool IA64InstrInfo::reverseBranchCondition(
    SmallVectorImpl<MachineOperand> &Cond) const {
  // A predicate condition with a second part can be reversed: insertBranch
  // gives the compare the complement relation. Others cannot (true).
  if (Cond.size() != 2 || !Cond[1].isImm())
    return true;
  Cond[1].setImm(!Cond[1].getImm());
  return false;
}

//===----------------------------------------------------------------------===//
// Predication (if-conversion)
//===----------------------------------------------------------------------===//

bool IA64InstrInfo::isPredicated(const MachineInstr &MI) const {
  return IA64::getPredFormByPred(MI.getOpcode()) != nullptr;
}

/// Return the predicated mov for a copy between two virtual registers of
/// the same kind (general or FP), or 0.
static unsigned predicatedCopyOpcode(const MachineInstr &MI) {
  if (!MI.isCopy() || MI.getOperand(0).getSubReg() ||
      MI.getOperand(1).getSubReg())
    return 0;
  Register Dst = MI.getOperand(0).getReg(), Src = MI.getOperand(1).getReg();
  if (!Dst.isVirtual() || !Src.isVirtual())
    return 0;
  const MachineRegisterInfo &MRI = MI.getMF()->getRegInfo();
  const TargetRegisterClass *DRC = MRI.getRegClass(Dst);
  const TargetRegisterClass *SRC = MRI.getRegClass(Src);
  if (IA64::GRRegClass.hasSubClassEq(DRC) &&
      IA64::GRRegClass.hasSubClassEq(SRC))
    return IA64::MOV_P;
  if (IA64::FPRegClass.hasSubClassEq(DRC) &&
      IA64::FPRegClass.hasSubClassEq(SRC))
    return IA64::FMOV_P;
  return 0;
}

bool IA64InstrInfo::isPredicable(const MachineInstr &MI) const {
  if (predicatedCopyOpcode(MI))
    return true;
  if (!IA64::getPredFormByBase(MI.getOpcode()))
    return false;
  for (const MachineOperand &MO : MI.operands())
    if (MO.isReg() && MO.isDef() && !MO.getReg().isVirtual())
      return false;
  return true;
}

/// Return the predicate that is the complement of virtual predicate \p P,
/// if the compare that sets \p P has two targets. Else return an invalid
/// register.
static Register findComplementPred(const MachineRegisterInfo &MRI,
                                   Register P) {
  MachineInstr *Cmp = MRI.getUniqueVRegDef(P);
  if (!Cmp || !IA64::getPairFormByPair(Cmp->getOpcode()))
    return Register();
  return Cmp->getOperand(0).getReg() == P ? Cmp->getOperand(1).getReg()
                                          : Cmp->getOperand(0).getReg();
}

/// Return the predicate that is the complement of virtual predicate \p P.
/// The compare that sets \p P becomes a compare with two targets
/// (IA64PairForms): the second target is the complement. Return an invalid
/// register if the compare has no such form.
static Register getComplementPred(const TargetInstrInfo &TII,
                                  MachineRegisterInfo &MRI, Register P) {
  if (Register C = findComplementPred(MRI, P))
    return C;
  MachineInstr *Cmp = MRI.getUniqueVRegDef(P);
  const IA64::IA64PairForm *F =
      Cmp ? IA64::getPairFormByBase(Cmp->getOpcode()) : nullptr;
  if (!F)
    return Register();
  Register C = MRI.createVirtualRegister(&IA64::PRRegClass);
  Cmp->setDesc(TII.get(F->Pair));
  Cmp->insert(Cmp->operands_begin() + 1,
              MachineOperand::CreateReg(C, /*isDef=*/true));
  return C;
}

/// Get the predicate register of branch condition \p Cond, or of its
/// complement if \p Invert is true (see getComplementPred). Return an
/// invalid register if the condition is not a virtual predicate or has no
/// complement.
static Register condPred(const TargetInstrInfo &TII, MachineRegisterInfo &MRI,
                         ArrayRef<MachineOperand> Cond, bool Invert) {
  if (Cond.empty() || !Cond[0].isReg() || !Cond[0].getReg().isVirtual())
    return Register();
  bool Reversed = Cond.size() == 2 && Cond[1].getImm();
  Register P = Cond[0].getReg();
  return Reversed != Invert ? getComplementPred(TII, MRI, P) : P;
}

unsigned IA64InstrInfo::getPredicatedOpcode(const MachineInstr &MI,
                                            unsigned &OldIdx) const {
  // A copy becomes a mov: its old value is operand 1.
  OldIdx = 1;
  if (unsigned Opc = predicatedCopyOpcode(MI))
    return Opc;
  const IA64::IA64PredForm *F = IA64::getPredFormByBase(MI.getOpcode());
  if (!F)
    return 0;
  OldIdx = F->OldIdx;
  return F->Pred;
}

void IA64InstrInfo::setPredicatedForm(MachineInstr &MI, unsigned Opc,
                                      unsigned OldIdx, Register Old,
                                      Register P) const {
  // The predicate goes after the explicit operands, before any implicit
  // one. Count them with the description of the base instruction.
  unsigned PredIdx = MI.getNumExplicitOperands() + (OldIdx ? 1 : 0);
  // The operand indexes change: tie the operands again from the new
  // description.
  for (MachineOperand &MO : MI.explicit_operands())
    if (MO.isReg() && MO.isUse() && MO.isTied())
      MI.untieRegOperand(MO.getOperandNo());
  MI.setDesc(get(Opc));
  if (OldIdx)
    MI.insert(MI.operands_begin() + OldIdx,
              MachineOperand::CreateReg(Old, false));
  MachineOperand PredMO = MachineOperand::CreateReg(P, false);
  if (PredIdx == MI.getNumOperands())
    MI.addOperand(PredMO);
  else
    MI.insert(MI.operands_begin() + PredIdx, PredMO);
  for (unsigned I = 0, E = MI.getNumExplicitOperands(); I != E; ++I) {
    int Def = MI.getDesc().getOperandConstraint(I, MCOI::TIED_TO);
    if (Def >= 0 && !MI.getOperand(I).isTied())
      MI.tieOperands(Def, I);
  }
}

bool IA64InstrInfo::PredicateInstruction(MachineInstr &MI,
                                         ArrayRef<MachineOperand> Cond) const {
  MachineBasicBlock &MBB = *MI.getParent();
  MachineRegisterInfo &MRI = MBB.getParent()->getRegInfo();
  if (!MRI.isSSA())
    return false;
  Register P = condPred(*this, MRI, Cond, /*Invert=*/false);
  if (!P)
    return false;

  unsigned OldIdx;
  unsigned Opc = getPredicatedOpcode(MI, OldIdx);
  if (!Opc)
    return false;
  // The old value: a new undefined register. insertSelect can replace it
  // with the value of the other path.
  Register Old;
  if (OldIdx) {
    Register Dst = MI.getOperand(0).getReg();
    Old = MRI.createVirtualRegister(MRI.getRegClass(Dst));
    BuildMI(MBB, MI, MI.getDebugLoc(), get(TargetOpcode::IMPLICIT_DEF), Old);
  }
  setPredicatedForm(MI, Opc, OldIdx, Old, P);
  return true;
}

/// Return the number of instructions of \p MBB, without debug instructions
/// and terminators.
static unsigned countInstrs(const MachineBasicBlock &MBB) {
  unsigned N = 0;
  for (const MachineInstr &MI : MBB)
    if (!MI.isDebugInstr() && !MI.isTerminator())
      ++N;
  return N;
}

/// The cost model of if-conversion. Itanium 2 issues six instructions in
/// one cycle. A correctly predicted branch costs approximately one cycle,
/// and a misprediction costs MispredictPenalty more. The static
/// misprediction rate is the probability of the less likely direction.
/// \p Wasted is the expected number of predicated instructions that do
/// nothing (their predicate is false).
static bool ifCvtGain(double Wasted, BranchProbability Prob) {
  constexpr double IssueWidth = 6, MispredictPenalty = 6, BranchCost = 1;
  double P = double(Prob.getNumerator()) / Prob.getDenominator();
  double Gain = BranchCost + MispredictPenalty * std::min(P, 1 - P);
  return Wasted / IssueWidth <= Gain;
}

/// Return true if the branch of the head block (the single predecessor of
/// \p MBB) lets PredicateInstruction predicate \p MBB. The block that is
/// not the branch target needs the reversed condition, which only an
/// invertible compare gives.
static bool canPredicateBlock(const IA64InstrInfo &TII,
                              MachineBasicBlock &MBB) {
  if (MBB.pred_size() != 1)
    return false;
  MachineBasicBlock *TBB = nullptr, *FBB = nullptr;
  SmallVector<MachineOperand, 2> Cond;
  if (TII.analyzeBranch(**MBB.pred_begin(), TBB, FBB, Cond) || Cond.empty() ||
      !Cond[0].isReg())
    return false;
  return &MBB == TBB || !TII.reverseBranchCondition(Cond);
}

bool IA64InstrInfo::isProfitableToIfCvt(MachineBasicBlock &MBB,
                                        unsigned NumCycles,
                                        unsigned ExtraPredCycles,
                                        BranchProbability Prob) const {
  if (!canPredicateBlock(*this, MBB))
    return false;
  // Prob is the probability of the edge from the head to the true block.
  // For a triangle, the predicated block runs on one of the two edges; the
  // caller does not say which, so use the worse case.
  unsigned N = countInstrs(MBB);
  double P = double(Prob.getNumerator()) / Prob.getDenominator();
  return ifCvtGain(N * std::max(P, 1 - P), Prob);
}

bool IA64InstrInfo::isProfitableToIfCvt(MachineBasicBlock &TMBB, unsigned,
                                        unsigned, MachineBasicBlock &FMBB,
                                        unsigned, unsigned,
                                        BranchProbability Prob) const {
  if (!canPredicateBlock(*this, TMBB) || !canPredicateBlock(*this, FMBB))
    return false;
  double P = double(Prob.getNumerator()) / Prob.getDenominator();
  return ifCvtGain(countInstrs(TMBB) * (1 - P) + countInstrs(FMBB) * P, Prob);
}

bool IA64InstrInfo::canInsertSelect(const MachineBasicBlock &MBB,
                                    ArrayRef<MachineOperand> Cond,
                                    Register DstReg, Register TrueReg,
                                    Register FalseReg,
                                    SelectExpansion &Exp) const {
  if (Cond.empty() || !Cond[0].isReg())
    return false;
  const MachineRegisterInfo &MRI = MBB.getParent()->getRegInfo();
  const TargetRegisterClass *RC = MRI.getRegClass(DstReg);
  if (!IA64::GRRegClass.hasSubClassEq(RC) &&
      !IA64::FPRegClass.hasSubClassEq(RC))
    return false;
  Exp.CondCycles = Exp.TrueCycles = Exp.FalseCycles = 1;
  Exp.NumInsts = 1;
  return true;
}

/// Make the predicated form that defines \p Val write \p Dst, with \p Other
/// as its old value, if that is correct: the form uses predicate \p P, its
/// old value is an IMPLICIT_DEF with no other use, \p Val has no other use,
/// and \p Other is available at the form. Return true if done.
static bool foldSelect(MachineRegisterInfo &MRI, MachineBasicBlock &MBB,
                       Register Dst, Register Val, Register Other,
                       Register P) {
  MachineInstr *Def = MRI.getUniqueVRegDef(Val);
  if (!P || !Def || Def->getParent() != &MBB)
    return false;
  const IA64::IA64PredForm *F = IA64::getPredFormByPred(Def->getOpcode());
  if (!F || !F->OldIdx || Def->getOperand(0).getReg() != Val ||
      Def->getOperand(Def->getNumExplicitOperands() - 1).getReg() != P ||
      !MRI.hasOneNonDBGUse(Val))
    return false;
  MachineOperand &OldMO = Def->getOperand(F->OldIdx);
  MachineInstr *OldDef = MRI.getUniqueVRegDef(OldMO.getReg());
  if (!OldDef || !OldDef->isImplicitDef() ||
      !MRI.hasOneNonDBGUse(OldMO.getReg()))
    return false;
  // Other must be defined before Def.
  if (MachineInstr *OD = MRI.getUniqueVRegDef(Other);
      OD && OD->getParent() == &MBB) {
    MachineBasicBlock::iterator I = MBB.begin();
    while (I != Def->getIterator() && &*I != OD)
      ++I;
    if (&*I != OD)
      return false;
  }
  if (!MRI.constrainRegClass(Other, MRI.getRegClass(Val)))
    return false;
  OldDef->eraseFromParent();
  OldMO.setReg(Other);
  MRI.replaceRegWith(Val, Dst);
  return true;
}

void IA64InstrInfo::insertSelect(MachineBasicBlock &MBB,
                                 MachineBasicBlock::iterator I,
                                 const DebugLoc &DL, Register DstReg,
                                 ArrayRef<MachineOperand> Cond,
                                 Register TrueReg, Register FalseReg) const {
  MachineRegisterInfo &MRI = MBB.getParent()->getRegInfo();
  bool Reversed = Cond.size() == 2 && Cond[1].getImm();
  Register P = Cond[0].getReg();
  // The predicate of each value, if it exists already. Do not give the
  // compare a second target only to look for a form that uses it.
  auto existing = [&](bool Invert) -> Register {
    return Reversed == Invert ? P : findComplementPred(MRI, P);
  };
  if (P.isVirtual() &&
      (foldSelect(MRI, MBB, DstReg, TrueReg, FalseReg, existing(false)) ||
       foldSelect(MRI, MBB, DstReg, FalseReg, TrueReg, existing(true))))
    return;

  // '(p) mov Dst = True', with Dst tied to False. A reversed condition
  // swaps the values.
  if (Reversed)
    std::swap(TrueReg, FalseReg);
  const TargetRegisterClass *RC = MRI.getRegClass(DstReg);
  unsigned Opc = IA64::FPRegClass.hasSubClassEq(RC) ? IA64::CFMOV : IA64::CMOV;
  BuildMI(MBB, I, DL, get(Opc), DstReg)
      .addReg(FalseReg)
      .addReg(TrueReg)
      .addReg(P);
}

/// The prologue and epilogue instructions are scheduling boundaries.
bool IA64InstrInfo::isSchedulingBoundary(const MachineInstr &MI,
                                         const MachineBasicBlock *MBB,
                                         const MachineFunction &MF) const {
  if (MI.getFlag(MachineInstr::FrameSetup) ||
      MI.getFlag(MachineInstr::FrameDestroy))
    return true;
  return TargetInstrInfo::isSchedulingBoundary(MI, MBB, MF);
}

static cl::opt<bool> EnableRotatingRegs(
    "ia64-rotating-regs", cl::Hidden, cl::init(true),
    cl::desc("Make kernel-only software-pipelined loops with the rotating "
             "registers of IA-64"));

static cl::opt<bool> EnableWhileLoops(
    "ia64-pipeline-while-loops", cl::Hidden, cl::init(true),
    cl::desc("Software-pipeline while loops with br.wtop and speculative "
             "stages"));

namespace {
/// The software pipeliner information of a counted loop. The loop ends with
/// br.cloop, and a mov to ar.lc in the preheader sets the count minus one.
/// Each prologue tests the count: it goes to the epilogue if ar.lc is zero,
/// else it decrements ar.lc (br.cloop to the next prologue, then a branch
/// to the epilogue). So the kernel runs once less for each prologue, and
/// the trip count needs no other change. If it can, the loop becomes a
/// kernel-only loop with rotating registers (IA64RotatingExpander).
///
/// A while loop ends with a br.cond back to the loop on the result of a
/// compare in the loop. Only IA64RotatingExpander can expand it (br.wtop).
class IA64PipelinerLoopInfo : public TargetInstrInfo::PipelinerLoopInfo {
  /// The br.cloop (or for a while loop the br.cond) at the end of the loop.
  MachineInstr *EndLoop;
  const IA64InstrInfo &TII;
  /// True for a while loop.
  bool IsWhile;
  /// The initiation interval of the schedule, if the loop can be a
  /// kernel-only loop with rotating registers, else 0.
  int RotatingII = 0;
  /// The stage limit of the generic expander (-pipeliner-max-stages).
  int GenericMaxStages = -1;

public:
  /// Make the information of a loop that ends with \p EndLoop. \p IsWhile
  /// is true for a while loop.
  IA64PipelinerLoopInfo(MachineInstr *EndLoop, const IA64InstrInfo &TII,
                        bool IsWhile)
      : EndLoop(EndLoop), TII(TII), IsWhile(IsWhile) {}

  /// Do not schedule the loop branches: they stay at the end of the kernel.
  bool shouldIgnoreForPipelining(const MachineInstr *MI) const override {
    return MI->isTerminator();
  }

  /// The count is only known at run time: go to the epilogue when no
  /// iteration is left, and take one iteration from ar.lc when one is left.
  /// The condition is BR_CEXIT, but insertBranch makes it with br.cloop:
  /// br.cexit also rotates the registers.
  std::optional<bool> createTripCountGreaterCondition(
      int TC, MachineBasicBlock &MBB,
      SmallVectorImpl<MachineOperand> &Cond) override {
    Cond.push_back(MachineOperand::CreateImm(IA64::BR_CEXIT));
    return std::nullopt;
  }

  /// A kernel-only loop with rotating registers has no prologue and no
  /// epilogue, so more stages cost no code: permit up to 24 stages. Keep
  /// the generic limit \p Option for the generic expander.
  int getMaxStages(int Option) override {
    GenericMaxStages = Option;
    if (!EnableRotatingRegs || Option < 0)
      return Option;
    return std::max(Option, 23);
  }

  /// Use the schedule if the loop can be a kernel-only loop with rotating
  /// registers (IA64RotatingExpander). Else use it only if no value lives
  /// longer than the initiation interval. The generic expander has no
  /// rotating registers: such a value needs a copy at the end of the kernel,
  /// and the copy waits for the latency of its writer (6 cycles for an FP
  /// load). Such a kernel is slower than the loop without pipelining.
  bool shouldUseSchedule(SwingSchedulerDAG &SSD, SMSchedule &SMS) override {
    int II = SMS.getInitiationInterval();
    RotatingII = 0;
    if (EnableRotatingRegs || IsWhile) {
      DenseMap<MachineInstr *, IA64RotatingExpander::Slot> Slots;
      unsigned Order = 0;
      int NumStages = SMS.getMaxStageCount() + 1;
      // The schedule is not final: a stage S instruction is at a cycle in
      // the S-th group of II cycles.
      for (int C = SMS.getFirstCycle(),
               E = SMS.getFirstCycle() + NumStages * II;
           C < E; ++C)
        for (SUnit *SU : SMS.getInstructions(C))
          Slots[SU->getInstr()] = {SMS.stageScheduled(SU),
                                   int(SMS.cycleScheduled(SU)), Order++};
      IA64RotatingExpander R(*EndLoop->getParent(), *EndLoop, TII, II,
                             NumStages, std::move(Slots), IsWhile);
      if (R.analyze()) {
        RotatingII = II;
        return true;
      }
    }
    // The generic expander cannot make a while loop.
    if (IsWhile)
      return false;
    // The generic expander makes a prologue and an epilogue for each stage.
    if (GenericMaxStages > -1 && int(SMS.getMaxStageCount()) > GenericMaxStages)
      return false;
    // The cycle of SU in the flat schedule, or -1 if it is not scheduled.
    auto CycleOf = [&](SUnit *SU) {
      int Stage = SMS.stageScheduled(SU);
      return Stage < 0 ? -1 : Stage * II + int(SMS.cycleScheduled(SU));
    };
    for (SUnit &SU : SSD.SUnits) {
      MachineInstr *MI = SU.getInstr();
      int Def = CycleOf(&SU);
      if (!MI || MI->isPHI() || Def < 0)
        continue;
      for (const SDep &Succ : SU.Succs) {
        if (Succ.getKind() != SDep::Data)
          continue;
        SUnit *User = Succ.getSUnit();
        if (!User->getInstr()->isPHI()) {
          int Use = CycleOf(User);
          if (Use >= 0 && Use - Def > II)
            return false;
          continue;
        }
        // A value for the next iteration: its users read the PHI there.
        for (const SDep &PhiSucc : User->Succs) {
          int Use = CycleOf(PhiSucc.getSUnit());
          if (PhiSucc.getKind() == SDep::Data && Use >= 0 &&
              Use + II - Def > II)
            return false;
        }
      }
    }
    return true;
  }

  /// Make a kernel-only loop with rotating registers if shouldUseSchedule
  /// found that it can. Examine the final schedule \p MS again: its order in
  /// a cycle can be different.
  /// A while loop that the expander rejects now stays as it is: the generic
  /// expander cannot make it.
  bool expandSchedule(ModuloSchedule &MS, LiveIntervals &LIS,
                      MachineDominatorTree *MDT) override {
    if (!RotatingII)
      return IsWhile;
    DenseMap<MachineInstr *, IA64RotatingExpander::Slot> Slots;
    unsigned Order = 0;
    int First = MS.getFirstCycle();
    for (MachineInstr *MI : MS.getInstructions()) {
      int Stage = MS.getStage(MI);
      Slots[MI] = {Stage, MS.getCycle(MI) - First - Stage * RotatingII,
                   Order++};
    }
    IA64RotatingExpander R(*EndLoop->getParent(), *EndLoop, TII, RotatingII,
                           MS.getNumStages(), std::move(Slots), IsWhile);
    if (!R.analyze())
      return IsWhile;
    R.expand(LIS, MDT);
    return true;
  }

  /// The generic expanders cannot make a while loop (br.wtop).
  bool canUseGenericExpander() override { return !IsWhile; }

  /// br.cexit in each prologue already took its iteration from ar.lc.
  void adjustTripCount(int TripCountAdjust) override {}

  /// The mov to ar.lc stays in the old preheader, before the prologues.
  void setPreheader(MachineBasicBlock *NewPreheader) override {}
};
} // end anonymous namespace

/// Get the operand index of the address of the load or store \p Opc, and in
/// \p IncIdx the index of its post-increment (0 if none). Return -1 if
/// \p Opc is not a load or store with one address register.
static int addressOperand(unsigned Opc, unsigned &IncIdx) {
  IncIdx = 0;
  switch (Opc) {
  case IA64::LD1:
  case IA64::LD2:
  case IA64::LD4:
  case IA64::LD8:
  case IA64::LDF4:
  case IA64::LDF8:
  case IA64::LDFE:
  case IA64::LDF_FILL:
    return 1;
  case IA64::ST1:
  case IA64::ST2:
  case IA64::ST4:
  case IA64::ST8:
  case IA64::STF4:
  case IA64::STF8:
  case IA64::STFE:
  case IA64::STF_SPILL:
    return 0;
  case IA64::LD1_POST:
  case IA64::LD2_POST:
  case IA64::LD4_POST:
  case IA64::LD8_POST:
  case IA64::LDF4_POST:
  case IA64::LDF8_POST:
    IncIdx = 3;
    return 2;
  case IA64::ST1_POST:
  case IA64::ST2_POST:
  case IA64::ST4_POST:
  case IA64::ST8_POST:
  case IA64::STF4_POST:
  case IA64::STF8_POST:
    IncIdx = 3;
    return 1;
  default:
    return -1;
  }
}

bool IA64InstrInfo::getMemOperandsWithOffsetWidth(
    const MachineInstr &MI, SmallVectorImpl<const MachineOperand *> &BaseOps,
    int64_t &Offset, bool &OffsetIsScalable, LocationSize &Width) const {
  unsigned IncIdx;
  int Idx = addressOperand(MI.getOpcode(), IncIdx);
  if (Idx < 0 || !MI.hasOneMemOperand())
    return false;
  const MachineOperand *Base = &MI.getOperand(Idx);
  if (!Base->isReg() && !Base->isFI())
    return false;
  Offset = 0;
  // IA-64 has no register + offset address. In SSA form, look through an
  // "adds rB = imm, rA" in the same block, so that a[i] and a[i - 1] get
  // the same base and different offsets. The pipeliner then knows that the
  // accesses do not overlap. A post-increment access keeps its own base.
  const MachineFunction &MF = *MI.getMF();
  const MachineRegisterInfo &MRI = MF.getRegInfo();
  if (!IncIdx && Base->isReg() && Base->getReg().isVirtual() && MRI.isSSA())
    if (const MachineInstr *Def = MRI.getUniqueVRegDef(Base->getReg()))
      if (Def->getOpcode() == IA64::ADDS &&
          Def->getParent() == MI.getParent() && Def->getOperand(1).isReg() &&
          Def->getOperand(1).getReg().isVirtual() &&
          Def->getOperand(2).isImm()) {
        Base = &Def->getOperand(1);
        Offset = Def->getOperand(2).getImm();
      }
  BaseOps.push_back(Base);
  OffsetIsScalable = false;
  Width = (*MI.memoperands_begin())->getSize();
  return true;
}

bool IA64InstrInfo::getIncrementValue(const MachineInstr &MI,
                                      int &Value) const {
  // An "adds r = imm, r" that steps a pointer in a loop.
  if (MI.getOpcode() == IA64::ADDS && MI.getOperand(2).isImm()) {
    Value = MI.getOperand(2).getImm();
    return true;
  }
  unsigned IncIdx;
  if (addressOperand(MI.getOpcode(), IncIdx) < 0 || !IncIdx ||
      !MI.getOperand(IncIdx).isImm())
    return false;
  Value = MI.getOperand(IncIdx).getImm();
  return true;
}

bool IA64InstrInfo::isPostIncrement(const MachineInstr &MI) const {
  unsigned IncIdx;
  return addressOperand(MI.getOpcode(), IncIdx) >= 0 && IncIdx;
}

std::unique_ptr<TargetInstrInfo::PipelinerLoopInfo>
IA64InstrInfo::analyzeLoopForPipelining(MachineBasicBlock *LoopBB) const {
  MachineBasicBlock::iterator I = LoopBB->getFirstTerminator();
  if (I != LoopBB->end() && I->getOpcode() == IA64::BRCOND_NOTCALL &&
      I->getOperand(1).getMBB() == LoopBB)
    return analyzeWhileLoop(*LoopBB, *I);
  if (I == LoopBB->end() || I->getOpcode() != IA64::BR_CLOOP ||
      I->getOperand(0).getMBB() != LoopBB)
    return nullptr;
  // The loop must not change ar.lc itself, other than with its br.cloop.
  for (const MachineInstr &MI : *LoopBB)
    if (&MI != &*I && (MI.readsRegister(IA64::AR_LC, nullptr) ||
                       MI.modifiesRegister(IA64::AR_LC, nullptr) ||
                       MI.isCall() || MI.isInlineAsm()))
      return nullptr;
  return std::make_unique<IA64PipelinerLoopInfo>(&*I, *this, false);
}

/// Return the pipeliner information of the while loop \p LoopBB that ends
/// with the branch \p Br back to the loop, or null. The branch condition
/// must be a compare in the loop, or a compare and parallel compares to the
/// same predicate (see getLoopConditionChain). Only the branch reads the
/// condition. The code after the loop can read the result of the first
/// compare only.
std::unique_ptr<TargetInstrInfo::PipelinerLoopInfo>
IA64InstrInfo::analyzeWhileLoop(MachineBasicBlock &LoopBB,
                                MachineInstr &Br) const {
  if (!EnableWhileLoops || !EnableRotatingRegs)
    return nullptr;

  const MachineRegisterInfo &MRI = LoopBB.getParent()->getRegInfo();
  Register P = Br.getOperand(0).getReg();
  if (!P.isVirtual() || !MRI.hasOneNonDBGUse(P))
    return nullptr;

  SmallVector<MachineInstr *, 4> Chain;
  if (!getLoopConditionChain(MRI, P, LoopBB, Chain))
    return nullptr;

  // ar.ec belongs to br.wtop. After br.cond, only a branch to the exit.
  for (const MachineInstr &MI : LoopBB) {
    if (MI.readsRegister(IA64::AR_EC, nullptr) ||
        MI.modifiesRegister(IA64::AR_EC, nullptr) || MI.isCall() ||
        MI.isInlineAsm())
      return nullptr;
    if (MI.isTerminator() && &MI != &Br && !MI.isUnconditionalBranch())
      return nullptr;
  }
  // Only the plain compare can have uses after the loop.
  for (unsigned I = 1, E = Chain.size() - 1; I < E; ++I)
    if (!MRI.hasOneNonDBGUse(Chain[I]->getOperand(0).getReg()))
      return nullptr;
  return std::make_unique<IA64PipelinerLoopInfo>(&Br, *this, true);
}

/// Copy the compare \p Cmp to each block after the loop that reads its
/// predicate, and make those uses read the copy. Add the copies to \p New.
/// The pipelined loop keeps its predicates in rotating registers, so they
/// are not live after it.
void IA64InstrInfo::rematerializeConditionUses(
    MachineInstr &Cmp, SmallVectorImpl<MachineInstr *> &New) const {
  MachineBasicBlock &LoopBB = *Cmp.getParent();
  MachineFunction &MF = *LoopBB.getParent();
  MachineRegisterInfo &MRI = MF.getRegInfo();
  Register P = Cmp.getOperand(0).getReg();
  SmallDenseMap<MachineBasicBlock *, Register, 4> Copies;
  for (MachineOperand &MO : llvm::make_early_inc_range(MRI.use_operands(P))) {
    MachineInstr &UseMI = *MO.getParent();
    MachineBasicBlock *UseBB = UseMI.getParent();
    if (UseBB == &LoopBB)
      continue;
    if (UseMI.isDebugInstr()) {
      MO.setReg(Register());
      continue;
    }
    Register &NewP = Copies[UseBB];
    if (!NewP) {
      NewP = MRI.createVirtualRegister(MRI.getRegClass(P));
      MachineInstr *Copy = MF.CloneMachineInstr(&Cmp);
      Copy->getOperand(0).setReg(NewP);
      UseBB->insert(UseBB->getFirstNonPHI(), Copy);
      New.push_back(Copy);
    }
    MO.setReg(NewP);
  }
}

/// Find the compare and the parallel compares in \p BB that compute the loop
/// condition \p P. Put them in \p Chain in program order.
bool IA64InstrInfo::getLoopConditionChain(
    const MachineRegisterInfo &MRI, Register P, const MachineBasicBlock &BB,
    SmallVectorImpl<MachineInstr *> &Chain) const {
  Chain.clear();
  while (Chain.size() < 4) {
    MachineInstr *MI = P.isVirtual() ? MRI.getUniqueVRegDef(P) : nullptr;
    unsigned OldIdx;
    if (!MI || MI->getParent() != &BB || MI->getNumExplicitDefs() != 1 ||
        !getPredicatedOpcode(*MI, OldIdx))
      return false;
    Chain.insert(Chain.begin(), MI);
    // A plain compare starts the chain.
    if (!MI->getOperand(0).isTied())
      return true;
    // A parallel compare reads its target: continue with the old value.
    if (IA64::getParCmpType(MI->getDesc()) == IA64::ParCmpNone)
      return false;
    P = MI->getOperand(MI->findTiedOperandIdx(0)).getReg();
    // Only the parallel compare can read the old value in the loop. Uses
    // after the loop are copied with rematerializeConditionUses.
    for (const MachineInstr &UseMI : MRI.use_nodbg_instructions(P))
      if (&UseMI != MI && (UseMI.getParent() == &BB || UseMI.isPHI()))
        return false;
  }
  return false;
}

/// Map the plain compare \p Opc to the predicated form of its or-type
/// parallel compare.
unsigned IA64InstrInfo::getPredicatedOrCompareOpcode(unsigned Opc) {
  unsigned Or;
  switch (Opc) {
  case IA64::CMPEQ:
    Or = IA64::CMPEQ_OR;
    break;
  case IA64::CMPEQI:
    Or = IA64::CMPEQI_OR;
    break;
  case IA64::CMPNE:
    Or = IA64::CMPNE_OR;
    break;
  case IA64::CMPNEI:
    Or = IA64::CMPNEI_OR;
    break;
  default:
    return 0;
  }
  return IA64::getPredFormByBase(Or)->Pred;
}

unsigned IA64InstrInfo::getSpeculativeLoadOpcode(unsigned Opc) {
  switch (Opc) {
  case IA64::LD1:
    return IA64::LD1_S;
  case IA64::LD2:
    return IA64::LD2_S;
  case IA64::LD4:
    return IA64::LD4_S;
  case IA64::LD8:
    return IA64::LD8_S;
  case IA64::LDF4:
    return IA64::LDF4_S;
  case IA64::LDF8:
    return IA64::LDF8_S;
  case IA64::LD1_POST:
    return IA64::LD1_S_POST;
  case IA64::LD2_POST:
    return IA64::LD2_S_POST;
  case IA64::LD4_POST:
    return IA64::LD4_S_POST;
  case IA64::LD8_POST:
    return IA64::LD8_S_POST;
  case IA64::LDF4_POST:
    return IA64::LDF4_S_POST;
  case IA64::LDF8_POST:
    return IA64::LDF8_S_POST;
  default:
    return 0;
  }
}

/// The speculative forms of each plain load.
static constexpr IA64SpecLoad SpecLoads[] = {
    {IA64::LD1, IA64::LD1_A, IA64::LD1_SA, IA64::LD1_C, false},
    {IA64::LD2, IA64::LD2_A, IA64::LD2_SA, IA64::LD2_C, false},
    {IA64::LD4, IA64::LD4_A, IA64::LD4_SA, IA64::LD4_C, false},
    {IA64::LD8, IA64::LD8_A, IA64::LD8_SA, IA64::LD8_C, false},
    {IA64::LDF4, IA64::LDF4_A, IA64::LDF4_SA, IA64::LDF4_C, true},
    {IA64::LDF8, IA64::LDF8_A, IA64::LDF8_SA, IA64::LDF8_C, true},
};

const IA64SpecLoad *llvm::findSpecLoadByPlain(unsigned Opc) {
  for (const IA64SpecLoad &S : SpecLoads)
    if (S.Plain == Opc)
      return &S;
  return nullptr;
}

const IA64SpecLoad *llvm::findSpecLoadByCheck(unsigned Opc) {
  for (const IA64SpecLoad &S : SpecLoads)
    if (S.Check == Opc)
      return &S;
  return nullptr;
}
