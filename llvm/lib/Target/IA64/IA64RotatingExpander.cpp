//===-- IA64RotatingExpander.cpp - Kernel-only loops with rotation --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The machine pipeliner gives a modulo schedule: each instruction of the loop
// body has a stage and a cycle in the kernel. The generic expanders make a
// prologue and an epilogue, and keep the values that live longer than one
// kernel iteration in copies. IA-64 has hardware for this:
//
// - br.ctop renames the rotating registers at the end of each iteration.
//   The value that is in f(N) moves to f(N+1). So a value that an
//   instruction writes to f(R) is in f(R+D) after D iterations, and the
//   next iteration can write f(R) again. No copy is necessary.
// - br.ctop also moves p(N) to p(N+1), and sets p16 to 1 while ar.lc is not
//   zero, else to 0. Stage S of the body runs under p(16+S). Thus the first
//   iterations run only the first stages (the prologue), and when ar.lc is
//   zero, ar.ec more iterations run only the last stages (the epilogue).
//
// So the loop is the kernel only, with N + S - 1 iterations for N source
// iterations and S stages. This expander makes it:
//
// - It puts each instruction of the body in its predicated form, under
//   p(16+stage), in the order of the kernel cycles.
// - An FP value gets a rotating register f(32+R). A use D iterations after
//   the definition reads f(32+R+D). The value for the first iteration of a
//   loop PHI goes into f(32+R+1-Sd) before the loop (Sd is the stage of the
//   definition). After the loop, the last value is in f(32+R+S-Sd).
// - A general register value stays in a virtual register. A use in the next
//   iteration reads a new PHI. The old value of the predicated definition
//   is that PHI too, so a disabled stage keeps the value.
// - Before the loop: ar.ec = S, save pr, pr.rot = 0x10000 (p16 = 1). After
//   the loop: copy the FP results, clrrrb, and restore p16-p63, which the
//   software conventions preserve.
//
// The rotating registers are reserved in all of the function.
//
//===----------------------------------------------------------------------===//

#include "IA64RotatingExpander.h"
#include "IA64InstrInfo.h"
#include "IA64MachineFunctionInfo.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SetVector.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/CodeGen/LiveIntervals.h"
#include "llvm/CodeGen/MachineDominators.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/Support/Debug.h"

using namespace llvm;

#define DEBUG_TYPE "ia64-rotating"

STATISTIC(NumRotatingLoops, "Number of loops with rotating registers");

/// The number of rotating FP registers (f32-f127) and predicates (p16-p63).
static constexpr int NumRotFRs = 96, NumRotPRs = 48;

/// Write why the expander cannot change the loop, and return false.
static bool reject(const char *Why) {
  LLVM_DEBUG(dbgs() << "IA64: no kernel-only loop: " << Why << "\n");
  return false;
}

/// Return true if \p RC is a general register class.
static bool isGRClass(const TargetRegisterClass *RC) {
  return IA64::GRRegClass.hasSubClassEq(RC);
}

/// Return true if \p RC is an FP register class.
static bool isFPClass(const TargetRegisterClass *RC) {
  return IA64::FPRegClass.hasSubClassEq(RC) ||
         IA64::FP80RegClass.hasSubClassEq(RC);
}

/// Return true if \p Reg is a rotating register.
static bool isRotating(MCRegister Reg) {
  return IA64::FRRotRegClass.contains(Reg) || IA64::PRRotRegClass.contains(Reg);
}

IA64RotatingExpander::IA64RotatingExpander(MachineBasicBlock &Loop,
                                           MachineInstr &EndLoop,
                                           const IA64InstrInfo &TII, int II,
                                           int NumStages,
                                           DenseMap<MachineInstr *, Slot> Slots)
    : Loop(Loop), EndLoop(EndLoop), TII(TII),
      MRI(Loop.getParent()->getRegInfo()), II(II), NumStages(NumStages),
      Slots(std::move(Slots)) {}

/// Examine the uses of the value \p Reg that the body defines: find the
/// distances in iterations, and for an FP value the rotating registers that
/// it needs. Return false if the expander cannot keep the value.
bool IA64RotatingExpander::analyzeValue(Register Reg, Value &V) {
  const Slot &D = Slots.find(V.Def)->second;
  int DefCycle = D.Stage * II + D.Offset;
  // Check a use in the slot U of a value from Carried (0 or 1) source
  // iterations before.
  auto CheckUse = [&](const Slot &U, int Carried) {
    int Dist = U.Stage + Carried - D.Stage;
    if (Dist < 0)
      return reject("a use before its definition");
    // In the same iteration, the definition must come first in the kernel.
    if (Dist == 0 &&
        std::make_pair(U.Offset, U.Order) <= std::make_pair(D.Offset, D.Order))
      return reject("a use before its definition in the kernel");
    if (V.IsFP) {
      V.Hi = std::max(V.Hi, Dist);
      return true;
    }
    // A general register value that lives longer than II cycles needs a
    // copy in each iteration, after its definition is complete.
    if (U.Stage * II + U.Offset + Carried * II - DefCycle > II)
      return reject("a general register value that lives longer than II");
    return true;
  };

  for (MachineInstr &UseMI : MRI.use_nodbg_instructions(Reg)) {
    if (UseMI.getParent() != &Loop) {
      V.LiveOut = true;
      continue;
    }
    if (UseMI.isPHI())
      continue; // V.Phi: its uses follow.
    const Slot *U = getSlot(&UseMI);
    if (!U)
      return reject("a use that the schedule does not hold");
    if (!CheckUse(*U, 0))
      return false;
  }
  if (V.Phi) {
    for (MachineInstr &UseMI :
         MRI.use_nodbg_instructions(V.Phi->getOperand(0).getReg())) {
      const Slot *U = getSlot(&UseMI);
      if (!U)
        return reject("a PHI use that the schedule does not hold");
      if (!CheckUse(*U, 1))
        return false;
    }
    if (V.IsFP) {
      // The first value goes in before the loop, at offset 1 - Sd.
      V.Lo = std::min(V.Lo, 1 - D.Stage);
      V.Hi = std::max(V.Hi, 1 - D.Stage);
    }
  }
  if (V.LiveOut && V.IsFP)
    V.Hi = std::max(V.Hi, NumStages - D.Stage);
  return true;
}

bool IA64RotatingExpander::analyze() {
  if (NumStages < 2 || NumStages > NumRotPRs)
    return reject("the number of stages");
  for (MachineBasicBlock *Pred : Loop.predecessors()) {
    if (Pred == &Loop)
      continue;
    if (Preheader)
      return reject("two preheaders");
    Preheader = Pred;
  }
  if (!Preheader || Preheader->succ_size() != 1 || Loop.succ_size() != 2)
    return reject("the shape of the loop");
  for (MachineBasicBlock *Succ : Loop.successors())
    if (Succ != &Loop)
      Exit = Succ;
  if (!Exit || Exit->isEHPad())
    return reject("the exit block");

  // The values of the body and their definitions. A general register value
  // keeps its last value when its stage is disabled only if its definition
  // has an old value: the predicated form has one, or the definition is tied
  // to the value of the PHI of the same register.
  DenseMap<Register, bool> KeepsValue;
  for (MachineInstr &MI : Loop) {
    if (MI.isDebugInstr() || MI.isPHI() || &MI == &EndLoop)
      continue;
    if (MI.isTerminator()) {
      // An unconditional branch to the exit can follow br.cloop.
      if (MI.isUnconditionalBranch() && MI.getOperand(0).isMBB() &&
          MI.getOperand(0).getMBB() == Exit)
        continue;
      return reject("a terminator");
    }
    const Slot *S = getSlot(&MI);
    unsigned OldIdx;
    if (!S || !TII.getPredicatedOpcode(MI, OldIdx)) {
      LLVM_DEBUG(dbgs() << MI);
      return reject(S ? "an instruction without a predicated form"
                      : "an instruction that the schedule does not hold");
    }
    for (const MachineOperand &MO : MI.operands()) {
      if (!MO.isReg() || !MO.getReg())
        continue;
      Register Reg = MO.getReg();
      if (Reg.isPhysical()) {
        // Only constant registers, such as r0 and f1, can be read.
        if (MO.isDef() || !MRI.isReserved(Reg) || isRotating(Reg))
          return reject("a physical register");
        continue;
      }
      if (!MO.isDef())
        continue;
      const TargetRegisterClass *RC = MRI.getRegClass(Reg);
      Value &V = Values[Reg];
      V.Def = &MI;
      V.Stage = S->Stage;
      V.IsFP = isFPClass(RC);
      if (!V.IsFP && !isGRClass(RC))
        return reject("a predicate value"); // It needs rotation too: not yet.
      if (OldIdx && MO.getOperandNo() == 0)
        KeepsValue[Reg] = true;
      else if (!MO.isTied() || V.IsFP)
        return reject("a definition without an old value");
    }
  }

  // The PHIs: one value from the preheader, one from the body.
  for (MachineInstr &Phi : Loop.phis()) {
    if (Phi.getNumOperands() != 5)
      return reject("a PHI with more than two inputs");
    unsigned LoopIdx = Phi.getOperand(2).getMBB() == &Loop ? 1 : 3;
    Register Res = Phi.getOperand(0).getReg();
    Register Next = Phi.getOperand(LoopIdx).getReg();
    auto It = Values.find(Next);
    if (It == Values.end() || It->second.Phi)
      return reject("a PHI that the body does not feed");
    It->second.Phi = &Phi;
    It->second.Init = Phi.getOperand(LoopIdx == 1 ? 3 : 1).getReg();
    for (MachineInstr &UseMI : MRI.use_nodbg_instructions(Res))
      if (UseMI.getParent() != &Loop || UseMI.isPHI())
        return reject("a PHI that is used after the loop");
  }

  // A tied definition keeps its value if it reads the PHI of its register.
  for (auto &[Reg, V] : Values) {
    if (KeepsValue.lookup(Reg))
      continue;
    for (const MachineOperand &MO : V.Def->defs()) {
      if (MO.getReg() != Reg)
        continue;
      Register In =
          V.Def->getOperand(V.Def->findTiedOperandIdx(MO.getOperandNo()))
              .getReg();
      KeepsValue[Reg] = V.Phi && V.Phi->getOperand(0).getReg() == In;
    }
  }

  // The values, in the order of the schedule. Give each FP value its
  // rotating registers.
  SmallVector<Register, 32> Order;
  for (auto &[Reg, V] : Values)
    Order.push_back(Reg);
  llvm::sort(Order, [&](Register A, Register B) {
    unsigned OA = Slots[Values[A].Def].Order, OB = Slots[Values[B].Def].Order;
    return OA != OB ? OA < OB : A < B;
  });
  int Next = 0;
  for (Register Reg : Order) {
    Value &V = Values[Reg];
    if (!analyzeValue(Reg, V))
      return false;
    // A general register value must keep its last value if a later stage
    // or the code after the loop can read it.
    if (!V.IsFP && (V.Phi || V.LiveOut) && !KeepsValue.lookup(Reg))
      return reject("a general register value that does not keep its value");
    if (!V.IsFP)
      continue;
    V.Rot = Next - V.Lo;
    Next = V.Rot + V.Hi + 1;
    if (Next > NumRotFRs)
      return reject("too many rotating FP registers");
  }
  LLVM_DEBUG(dbgs() << "IA64: kernel-only loop " << printMBBReference(Loop)
                    << ", " << NumStages << " stages, II " << II << ", " << Next
                    << " rotating FP registers\n");
  return true;
}

/// Return a PHI that gives the value of the general register \p Reg in the
/// last iteration. Before the loop it is the value of the loop PHI of
/// \p Reg, or undefined. Add new instructions out of the loop to \p New.
Register IA64RotatingExpander::prevValue(Register Reg,
                                         SmallVectorImpl<MachineInstr *> &New) {
  auto It = PrevValue.find(Reg);
  if (It != PrevValue.end())
    return It->second;
  const Value &V = Values.find(Reg)->second;
  const TargetRegisterClass *RC = MRI.getRegClass(Reg);
  Register Init = V.Init;
  if (!Init) {
    Init = MRI.createVirtualRegister(RC);
    New.push_back(BuildMI(*Preheader, Preheader->getFirstTerminator(),
                          DebugLoc(), TII.get(TargetOpcode::IMPLICIT_DEF),
                          Init));
  }
  Register Prev = MRI.createVirtualRegister(RC);
  BuildMI(Loop, Loop.begin(), DebugLoc(), TII.get(TargetOpcode::PHI), Prev)
      .addReg(Init)
      .addMBB(Preheader)
      .addReg(Reg)
      .addMBB(&Loop);
  PrevValue[Reg] = Prev;
  return Prev;
}

/// Return the register that an instruction at stage \p UseStage reads in
/// place of \p Reg: a rotating register for an FP value. Add new
/// instructions out of the loop to \p New.
Register IA64RotatingExpander::mapUse(Register Reg, int UseStage,
                                      SmallVectorImpl<MachineInstr *> &New) {
  if (!Reg.isVirtual())
    return Reg;
  int Carried = 0;
  auto It = Values.find(Reg);
  if (It == Values.end()) {
    // The result of a loop PHI: the value of the last iteration.
    MachineInstr *Def = MRI.getVRegDef(Reg);
    if (!Def || !Def->isPHI() || Def->getParent() != &Loop)
      return Reg; // A loop invariant.
    unsigned LoopIdx = Def->getOperand(2).getMBB() == &Loop ? 1 : 3;
    Reg = Def->getOperand(LoopIdx).getReg();
    It = Values.find(Reg);
    Carried = 1;
  }
  const Value &V = It->second;
  int Dist = UseStage + Carried - V.Stage;
  if (V.IsFP)
    return IA64::FRRotRegClass.getRegister(V.Rot + Dist);
  return Dist == 0 ? Reg : prevValue(Reg, New);
}

void IA64RotatingExpander::expand(LiveIntervals &LIS,
                                  MachineDominatorTree *MDT) {
  MachineFunction &MF = *Loop.getParent();
  MF.getInfo<IA64FunctionInfo>()->setUsesRotatingRegs();
  MRI.freezeReservedRegs();
  DebugLoc DL = EndLoop.getDebugLoc();
  SmallVector<MachineInstr *, 16> New;

  // The registers whose live intervals change, and the instructions that
  // leave the slot index maps until the end.
  SetVector<Register> Regs;
  for (MachineInstr &MI : Loop) {
    for (const MachineOperand &MO : MI.operands())
      if (MO.isReg() && MO.getReg().isVirtual())
        Regs.insert(MO.getReg());
    if (!MI.isDebugInstr())
      LIS.RemoveMachineInstrFromMaps(MI);
  }

  // A new exit block for the code after the loop.
  MachineBasicBlock *NewExit = MF.CreateMachineBasicBlock(Loop.getBasicBlock());
  MF.insert(std::next(Loop.getIterator()), NewExit);
  LIS.insertMBBInMaps(NewExit);
  Loop.replaceSuccessor(Exit, NewExit);
  NewExit->addSuccessor(Exit);
  Exit->replacePhiUsesWith(&Loop, NewExit);
  if (NewExit->getNextNode() != Exit)
    New.push_back(BuildMI(NewExit, DL, TII.get(IA64::BR_NOTCALL)).addMBB(Exit));
  if (MDT) {
    MDT->addNewBlock(NewExit, &Loop);
    if (MDT->getNode(Exit)->getIDom()->getBlock() == &Loop)
      MDT->changeImmediateDominator(Exit, NewExit);
  }

  // Before the loop: ar.ec, save pr, and enable stage 0 only.
  MachineBasicBlock::iterator PI = Preheader->getFirstTerminator();
  Register EC = MRI.createVirtualRegister(&IA64::GRRegClass);
  Register SavedPR = MRI.createVirtualRegister(&IA64::GRRegClass);
  New.push_back(BuildMI(*Preheader, PI, DL, TII.get(IA64::MOVSIMM14), EC)
                    .addImm(NumStages));
  New.push_back(
      BuildMI(*Preheader, PI, DL, TII.get(IA64::MOV_TO_AR_EC)).addReg(EC));
  New.push_back(BuildMI(*Preheader, PI, DL,
                        TII.get(IA64::SPILL_ALL_PREDICATES_TO_GR), SavedPR));
  New.push_back(BuildMI(*Preheader, PI, DL, TII.get(IA64::MOV_TO_PR_ROT_P16)));

  // The FP values: the first value of a loop PHI before the loop, and the
  // last value after the loop.
  MachineBasicBlock::iterator EI = NewExit->begin();
  for (auto &[Reg, V] : Values) {
    if (!V.IsFP)
      continue;
    if (V.Phi)
      New.push_back(
          BuildMI(*Preheader, PI, DL, TII.get(TargetOpcode::COPY),
                  IA64::FRRotRegClass.getRegister(V.Rot + 1 - V.Stage))
              .addReg(V.Init));
    if (!V.LiveOut)
      continue;
    Register Out = MRI.createVirtualRegister(MRI.getRegClass(Reg));
    New.push_back(BuildMI(*NewExit, EI, DL, TII.get(TargetOpcode::COPY), Out)
                      .addReg(IA64::FRRotRegClass.getRegister(
                          V.Rot + NumStages - V.Stage)));
    for (MachineOperand &MO : llvm::make_early_inc_range(MRI.use_operands(Reg)))
      if (MO.getParent()->getParent() != &Loop &&
          MO.getParent()->getParent() != NewExit)
        MO.setReg(Out);
    Regs.insert(Out);
  }
  // After the loop: set the rotating register bases to zero, and give back
  // p16-p63.
  New.push_back(BuildMI(*NewExit, EI, DL, TII.get(IA64::CLRRRB)));
  New.push_back(
      BuildMI(*NewExit, EI, DL, TII.get(IA64::FILL_ROTATING_PREDICATES_FROM_GR))
          .addReg(SavedPR));

  // The body: map the operands, then predicate each instruction.
  SmallVector<MachineInstr *, 32> Body;
  for (auto &[MI, S] : Slots)
    if (!MI->isPHI())
      Body.push_back(MI);
  llvm::sort(Body, [&](MachineInstr *A, MachineInstr *B) {
    const Slot &SA = Slots[A], &SB = Slots[B];
    return std::make_pair(SA.Offset, SA.Order) <
           std::make_pair(SB.Offset, SB.Order);
  });
  for (MachineInstr *MI : Body) {
    const Slot &S = Slots[MI];
    unsigned OldIdx;
    unsigned Opc = TII.getPredicatedOpcode(*MI, OldIdx);
    assert(Opc && "analyze() accepted an instruction without a predicate");
    for (MachineOperand &MO : MI->operands()) {
      if (!MO.isReg() || !MO.getReg().isVirtual())
        continue;
      if (MO.isDef()) {
        const Value &V = Values.find(MO.getReg())->second;
        if (V.IsFP)
          MO.setReg(IA64::FRRotRegClass.getRegister(V.Rot));
        continue;
      }
      MO.setReg(mapUse(MO.getReg(), S.Stage, New));
    }
    Register Old;
    if (OldIdx) {
      Register Dst = MI->getOperand(0).getReg();
      Old = Dst.isPhysical() ? Dst : prevValue(Dst, New);
    }
    TII.setPredicatedForm(*MI, Opc, OldIdx, Old,
                          IA64::PRRotRegClass.getRegister(S.Stage));
  }

  // The kernel order, and br.ctop in place of br.cloop. The old PHIs and
  // the debug values of the body go away: no register holds the value of
  // one iteration all through the loop.
  for (MachineInstr &MI : llvm::make_early_inc_range(Loop)) {
    if (MI.isPHI() && !PrevValue.empty() &&
        llvm::is_contained(llvm::make_second_range(PrevValue),
                           MI.getOperand(0).getReg()))
      continue;
    if (MI.isPHI() || MI.isDebugInstr() || MI.isTerminator())
      MI.eraseFromParent();
    else
      MI.removeFromParent();
  }
  for (MachineInstr *MI : Body)
    Loop.insert(Loop.end(), MI);
  BuildMI(&Loop, DL, TII.get(IA64::BR_CTOP)).addMBB(&Loop);

  // A debug value after the loop of an FP value has no register now.
  for (auto &[Reg, V] : Values)
    if (V.IsFP)
      for (MachineOperand &MO :
           llvm::make_early_inc_range(MRI.use_operands(Reg)))
        if (MO.isDebug())
          MO.setReg(Register());

  // The slot indexes and the live intervals.
  for (MachineInstr &MI : Loop)
    LIS.InsertMachineInstrInMaps(MI);
  for (MachineInstr *MI : New)
    if (!LIS.getSlotIndexes()->hasIndex(*MI))
      LIS.InsertMachineInstrInMaps(*MI);
  for (MachineInstr *MI : New)
    for (const MachineOperand &MO : MI->operands())
      if (MO.isReg() && MO.getReg().isVirtual())
        Regs.insert(MO.getReg());
  for (MachineInstr &MI : Loop)
    for (const MachineOperand &MO : MI.operands())
      if (MO.isReg() && MO.getReg().isVirtual())
        Regs.insert(MO.getReg());
  for (Register Reg : Regs) {
    if (LIS.hasInterval(Reg))
      LIS.removeInterval(Reg);
    if (!MRI.reg_nodbg_empty(Reg))
      LIS.createAndComputeVirtRegInterval(Reg);
  }
  for (MCPhysReg R : IA64::FRRotRegClass)
    LIS.removeAllRegUnitsForPhysReg(R);
  for (MCPhysReg R : IA64::PRRotRegClass)
    LIS.removeAllRegUnitsForPhysReg(R);
  ++NumRotatingLoops;
}
