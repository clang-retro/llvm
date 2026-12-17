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
#include "IA64Subtarget.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "llvm/CodeGen/LiveIntervals.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachinePipeliner.h"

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

  // Otherwise MOV works for both general and FP registers.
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

  if (RC == &IA64::FPRegClass) {
    BuildMI(MBB, MI, DL, get(IA64::STF_SPILL))
        .addFrameIndex(FrameIdx)
        .addReg(SrcReg, getKillRegState(isKill));
  } else if (IA64::GRRegClass.hasSubClassEq(RC)) {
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

  if (RC == &IA64::FPRegClass) {
    BuildMI(MBB, MI, DL, get(IA64::LDF_FILL), DestReg).addFrameIndex(FrameIdx);
  } else if (IA64::GRRegClass.hasSubClassEq(RC)) {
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

/// True if \p Opc is a branch on ar.lc: 'br.cloop TBB' or 'br.cexit TBB'.
static bool isLoopBranchOpcode(unsigned Opc) {
  return Opc == IA64::BR_CLOOP || Opc == IA64::BR_CEXIT;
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
    MachineInstr *Def = MRI.getVRegDef(Pred);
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
        Cmp = MBB.getParent()->getRegInfo().getVRegDef(Pred);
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

/// Return the predicate that is the complement of virtual predicate \p P.
/// The compare that sets \p P gets a copy with the complement relation
/// directly after it, or an earlier copy is used again. Return an invalid
/// register if the compare has no complement relation.
static Register getComplementPred(const TargetInstrInfo &TII,
                                  MachineRegisterInfo &MRI, Register P) {
  MachineInstr *Cmp = MRI.getVRegDef(P);
  unsigned Inv = Cmp ? invertedCompare(Cmp->getOpcode()) : 0;
  if (!Inv)
    return Register();
  MachineBasicBlock::iterator Next = std::next(Cmp->getIterator());
  // A copy that an earlier call made.
  if (Next != Cmp->getParent()->end() && Next->getOpcode() == Inv &&
      Next->getNumOperands() == Cmp->getNumOperands() &&
      std::equal(Cmp->operands_begin() + 1, Cmp->operands_end(),
                 Next->operands_begin() + 1,
                 [](const MachineOperand &A, const MachineOperand &B) {
                   return A.isIdenticalTo(B) ||
                          (A.isReg() && B.isReg() && A.getReg() == B.getReg());
                 }))
    return Next->getOperand(0).getReg();
  Register C = MRI.createVirtualRegister(&IA64::PRRegClass);
  MachineInstr *Copy = Cmp->getMF()->CloneMachineInstr(Cmp);
  Copy->setDesc(TII.get(Inv));
  Copy->getOperand(0).setReg(C);
  for (MachineOperand &MO : Copy->uses())
    if (MO.isReg())
      MO.setIsKill(false);
  for (MachineOperand &MO : Cmp->uses())
    if (MO.isReg())
      MO.setIsKill(false);
  Cmp->getParent()->insertAfter(Cmp->getIterator(), Copy);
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

bool IA64InstrInfo::PredicateInstruction(MachineInstr &MI,
                                         ArrayRef<MachineOperand> Cond) const {
  MachineBasicBlock &MBB = *MI.getParent();
  MachineRegisterInfo &MRI = MBB.getParent()->getRegInfo();
  if (!MRI.isSSA())
    return false;
  Register P = condPred(*this, MRI, Cond, /*Invert=*/false);
  if (!P)
    return false;

  unsigned Opc = predicatedCopyOpcode(MI);
  bool HasOld = true;
  if (!Opc) {
    const IA64::IA64PredForm *F = IA64::getPredFormByBase(MI.getOpcode());
    if (!F)
      return false;
    Opc = F->Pred;
    HasOld = F->HasOld;
  }
  // The predicate goes after the explicit operands, before any implicit
  // one. Count them with the description of the base instruction.
  unsigned PredIdx = MI.getNumExplicitOperands() + HasOld;
  MI.setDesc(get(Opc));
  if (HasOld) {
    // The old value: a new undefined register. insertSelect can replace it
    // with the value of the other path.
    Register Dst = MI.getOperand(0).getReg();
    Register Old = MRI.createVirtualRegister(MRI.getRegClass(Dst));
    BuildMI(MBB, MI, MI.getDebugLoc(), get(TargetOpcode::IMPLICIT_DEF), Old);
    MI.insert(MI.operands_begin() + 1, MachineOperand::CreateReg(Old, false));
  }
  MachineOperand PredMO = MachineOperand::CreateReg(P, false);
  if (PredIdx == MI.getNumOperands())
    MI.addOperand(PredMO);
  else
    MI.insert(MI.operands_begin() + PredIdx, PredMO);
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
  MachineInstr *Def = MRI.getVRegDef(Val);
  if (!P || !Def || Def->getParent() != &MBB)
    return false;
  const IA64::IA64PredForm *F = IA64::getPredFormByPred(Def->getOpcode());
  if (!F || !F->HasOld ||
      Def->getOperand(Def->getNumExplicitOperands() - 1).getReg() != P ||
      !MRI.hasOneNonDBGUse(Val))
    return false;
  MachineOperand &OldMO = Def->getOperand(1);
  MachineInstr *OldDef = MRI.getVRegDef(OldMO.getReg());
  if (!OldDef || !OldDef->isImplicitDef() ||
      !MRI.hasOneNonDBGUse(OldMO.getReg()))
    return false;
  // Other must be defined before Def.
  if (MachineInstr *OD = MRI.getVRegDef(Other); OD && OD->getParent() == &MBB) {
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
  // The predicate of each value, if it exists already. Do not make a
  // complement compare only to look for a predicated form that uses it.
  auto existing = [&](bool Invert) -> Register {
    if (Reversed == Invert)
      return P;
    MachineInstr *Cmp = P.isVirtual() ? MRI.getVRegDef(P) : nullptr;
    if (!Cmp)
      return Register();
    MachineBasicBlock::iterator Next = std::next(Cmp->getIterator());
    if (Next == Cmp->getParent()->end() ||
        Next->getOpcode() != invertedCompare(Cmp->getOpcode()))
      return Register();
    return Next->getOperand(0).getReg();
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

namespace {
/// The software pipeliner information of a counted loop. The loop ends with
/// br.cloop, and a mov to ar.lc in the preheader sets the count minus one.
/// Each prologue tests the count with br.cexit: it branches to the epilogue
/// if ar.lc is zero, else it decrements ar.lc. So the kernel runs once less
/// for each prologue, and the trip count needs no other change.
class IA64PipelinerLoopInfo : public TargetInstrInfo::PipelinerLoopInfo {
  /// The br.cloop at the end of the loop.
  MachineInstr *EndLoop;

public:
  /// Make the information of a loop that ends with \p EndLoop.
  explicit IA64PipelinerLoopInfo(MachineInstr *EndLoop) : EndLoop(EndLoop) {}

  /// Do not schedule the loop branch: it stays at the end of the kernel.
  bool shouldIgnoreForPipelining(const MachineInstr *MI) const override {
    return MI == EndLoop;
  }

  /// The count is only known at run time: br.cexit branches to the epilogue
  /// when no iteration is left, and takes one iteration from ar.lc when one
  /// is left.
  std::optional<bool> createTripCountGreaterCondition(
      int TC, MachineBasicBlock &MBB,
      SmallVectorImpl<MachineOperand> &Cond) override {
    Cond.push_back(MachineOperand::CreateImm(IA64::BR_CEXIT));
    return std::nullopt;
  }

  /// Use the schedule only if no value lives longer than the initiation
  /// interval. The expander has no rotating registers: such a value needs a
  /// copy at the end of the kernel, and the copy waits for the latency of
  /// its writer (6 cycles for an FP load). Such a kernel is slower than the
  /// loop without pipelining.
  bool shouldUseSchedule(SwingSchedulerDAG &SSD, SMSchedule &SMS) override {
    int II = SMS.getInitiationInterval();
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

  /// br.cexit in each prologue already took its iteration from ar.lc.
  void adjustTripCount(int TripCountAdjust) override {}

  /// The mov to ar.lc stays in the old preheader, before the prologues.
  void setPreheader(MachineBasicBlock *NewPreheader) override {}
};
} // end anonymous namespace

std::unique_ptr<TargetInstrInfo::PipelinerLoopInfo>
IA64InstrInfo::analyzeLoopForPipelining(MachineBasicBlock *LoopBB) const {
  MachineBasicBlock::iterator I = LoopBB->getFirstTerminator();
  if (I == LoopBB->end() || I->getOpcode() != IA64::BR_CLOOP ||
      I->getOperand(0).getMBB() != LoopBB)
    return nullptr;
  // The loop must not change ar.lc itself, other than with its br.cloop.
  for (const MachineInstr &MI : *LoopBB)
    if (&MI != &*I && (MI.readsRegister(IA64::AR_LC, nullptr) ||
                       MI.modifiesRegister(IA64::AR_LC, nullptr) ||
                       MI.isCall() || MI.isInlineAsm()))
      return nullptr;
  return std::make_unique<IA64PipelinerLoopInfo>(&*I);
}
