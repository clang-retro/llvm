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
#include "IA64RegisterInfo.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SetVector.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/CodeGen/LiveIntervals.h"
#include "llvm/CodeGen/MachineDominators.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Debug.h"

using namespace llvm;

#define DEBUG_TYPE "ia64-rotating"

STATISTIC(NumRotatingLoops, "Number of loops with rotating registers");
STATISTIC(NumWhileLoops, "Number of while loops with br.wtop");

static cl::opt<bool> EnableRotatingGRs(
    "ia64-rotating-grs", cl::Hidden, cl::init(true),
    cl::desc("Keep the general register values of a pipelined loop that "
             "live longer than one iteration in rotating registers"));

// A test option: the kernel also checks a value that is always NaT, so that
// the recovery code runs for each iteration. A simulator that does not
// defer faults to NaT can then test the recovery code.
static cl::opt<bool> WhileRecoveryTest(
    "ia64-while-recovery-test", cl::Hidden, cl::init(false),
    cl::desc("Test only: run the recovery code of each pipelined while loop "
             "for each iteration"));

/// The number of rotating FP registers (f32-f127) and predicates (p16-p63),
/// and the most rotating general registers that a loop can use. The other
/// stacked registers stay for the values of the rest of the function.
static constexpr int NumRotFRs = 96, NumRotPRs = 48, MaxRotGRs = 48;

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

IA64RotatingExpander::IA64RotatingExpander(
    MachineBasicBlock &Loop, MachineInstr &EndLoop, const IA64InstrInfo &TII,
    int II, int NumStages, DenseMap<MachineInstr *, Slot> Slots, bool IsWhile)
    : Loop(Loop), EndLoop(EndLoop), TII(TII),
      MRI(Loop.getParent()->getRegInfo()), II(II), NumStages(NumStages),
      Slots(std::move(Slots)), IsWhile(IsWhile) {}

/// For a while loop, return true if \p MI at the slot \p S can be in the
/// kernel. The stages before the last one run before the loop knows that
/// their iteration exists, so their instructions must have no effect other
/// than their results: loads become ld.s, and nothing else can fault or
/// store.
bool IA64RotatingExpander::analyzeWhileInstr(MachineInstr &MI, const Slot &S) {
  if (llvm::is_contained(ExitChain, &MI))
    return S.Stage == NumStages - 1 ||
           reject("a loop condition that is not in the last stage");
  if (!isSpeculative(S.Stage))
    return true;
  if (MI.mayStore() || MI.isCall() || MI.hasUnmodeledSideEffects() ||
      MI.mayRaiseFPException())
    return reject("an instruction that cannot run speculatively");
  if (MI.mayLoad() &&
      (MI.hasOrderedMemoryRef() ||
       !IA64InstrInfo::getSpeculativeLoadOpcode(MI.getOpcode())))
    return reject("a load without a speculative form");
  return true;
}

/// Examine the uses of the value \p Reg that the body defines: find the
/// distances in iterations, and for an FP value the rotating registers that
/// it needs. Return false if the expander cannot keep the value.
bool IA64RotatingExpander::analyzeValue(Register Reg, Value &V) {
  const Slot &D = Slots.find(V.Def)->second;
  // Check a use in the slot U of a value from Carried (0 or 1) source
  // iterations before.
  auto CheckUse = [&](const Slot &U, int Carried) {
    int Dist = U.Stage + Carried - D.Stage;
    if (Dist < 0)
      return reject("a use before its definition");
    V.MaxDist = std::max(V.MaxDist, Dist);
    // In the same iteration, the definition must come first in the kernel.
    if (Dist == 0 &&
        std::make_pair(U.Offset, U.Order) <= std::make_pair(D.Offset, D.Order))
      return reject("a use before its definition in the kernel");
    if (V.IsFP) {
      V.Hi = std::max(V.Hi, Dist);
      return true;
    }
    // A general register value that a use reads D > 1 iterations of the
    // kernel later goes through a chain of D PHIs (see olderValue). The
    // register allocator makes a copy for each PHI that it cannot coalesce.
    return true;
  };

  for (MachineInstr &UseMI : MRI.use_nodbg_instructions(Reg)) {
    if (UseMI.getParent() != &Loop) {
      V.LiveOut = true;
      continue;
    }
    // expandWhile copies the first compare of the loop condition to the
    // code after the loop that reads its predicate.
    if (CondLiveOut && &UseMI == ExitChain.front())
      V.LiveOut = true;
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
      if (UseMI.getParent() != &Loop)
        continue; // V.PhiLiveOut.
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

bool IA64RotatingExpander::isReadInLastStage(Register Reg) const {
  // The value of a PHI result is the loop value that feeds the PHI.
  if (MachineInstr *Def = MRI.getVRegDef(Reg);
      Def && Def->isPHI() && Def->getParent() == &Loop)
    Reg =
        Def->getOperand(Def->getOperand(2).getMBB() == &Loop ? 1 : 3).getReg();
  auto It = Values.find(Reg);
  if (It == Values.end())
    return true; // A loop invariant: it is not NaT.
  if (It->second.LiveOut)
    return true;
  SmallVector<Register, 2> Regs = {Reg};
  if (It->second.Phi)
    Regs.push_back(It->second.Phi->getOperand(0).getReg());
  for (Register R : Regs)
    for (MachineInstr &UseMI : MRI.use_nodbg_instructions(R))
      if (const Slot *U = getSlot(&UseMI);
          U && !UseMI.isPHI() && U->Stage == NumStages - 1)
        return true;
  return false;
}

/// Return true if an instruction after the loop reads \p Reg.
bool IA64RotatingExpander::hasUseAfterLoop(Register Reg) const {
  return llvm::any_of(
      MRI.use_nodbg_instructions(Reg),
      [&](const MachineInstr &MI) { return MI.getParent() != &Loop; });
}

MCRegister IA64RotatingExpander::rotReg(const Value &V, int Off) const {
  if (V.IsFP)
    return IA64::FRRotRegClass.getRegister(V.Rot + Off);
  if (V.RotPR)
    return IA64::PRRotRegClass.getRegister(V.Rot + Off);
  return getIA64StackedGPR(V.Rot + Off);
}

void IA64RotatingExpander::addRotGRDefs(MachineFunction &MF) const {
  unsigned Size = MF.getInfo<IA64FunctionInfo>()->getRotatingGRs();
  for (MachineBasicBlock &MBB : MF)
    for (MachineInstr &MI : MBB) {
      unsigned Opc = MI.getOpcode();
      if (Opc != IA64::BR_CTOP && Opc != IA64::BR_WTOP && Opc != IA64::CLRRRB)
        continue;
      // An earlier loop can have a smaller area: add only the new registers.
      for (unsigned I = 0; I < Size; ++I) {
        MCRegister Reg = getIA64StackedGPR(I);
        if (MI.findRegisterDefOperandIdx(Reg, /*TRI=*/nullptr) == -1)
          MI.addOperand(MF, MachineOperand::CreateReg(Reg, /*isDef=*/true,
                                                      /*isImp=*/true));
      }
    }
}

bool IA64RotatingExpander::analyze() {
  if (NumStages < 2 || NumStages > NumRotPRs)
    return reject("the number of stages");
  // In a while loop, the loop condition is in the last stage. So when a
  // check finds a NaT, no earlier iteration has a stage to finish, and the
  // recovery code can start the kernel again.
  if (IsWhile) {
    if (!TII.getLoopConditionChain(MRI, EndLoop.getOperand(0).getReg(), Loop,
                                   ExitChain))
      return reject("the loop condition");
    ExitCmp = ExitChain.back();
    for (MachineInstr *MI : ExitChain)
      ExitPreds.push_back(MI->getOperand(0).getReg());
    CondLiveOut = hasUseAfterLoop(ExitPreds.front());
    // br.wtop puts 0 in p16, so p(15+L) is 0 at the start of each iteration
    // in which p(16+L), the predicate of the last stage, is 1.
    OrChain = ExitChain.size() > 1 &&
              IA64InstrInfo::getPredicatedOrCompareOpcode(
                  ExitChain.front()->getOpcode()) &&
              llvm::all_of(llvm::drop_begin(ExitChain), [](MachineInstr *MI) {
                return IA64::getParCmpType(MI->getDesc()) == IA64::ParCmpOr;
              });
  }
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
  EntryBB = Preheader;
  LatchBB = &Loop;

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
    if (!S)
      return reject("an instruction that the schedule does not hold");
    if (IsWhile && !analyzeWhileInstr(MI, *S))
      return false;
    if (llvm::is_contained(ExitChain, &MI))
      continue; // It writes p(15+L): see expandWhile.
    // The speculative stages of a while loop run in each iteration of the
    // kernel: they are not predicated, so their values need no old value.
    bool Unpredicated = isSpeculative(S->Stage);
    unsigned OldIdx = 0;
    if (!Unpredicated && !TII.getPredicatedOpcode(MI, OldIdx)) {
      LLVM_DEBUG(dbgs() << MI);
      return reject("an instruction without a predicated form");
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
      V.IsPred = IA64::PRRegClass.hasSubClassEq(RC);
      if (!V.IsFP && !V.IsPred && !isGRClass(RC))
        return reject("a register class without rotation");
      if (Unpredicated || (OldIdx && MO.getOperandNo() == 0))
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
    // The recovery code of a while loop reads the values of the last
    // iteration in general registers only.
    if (IsWhile && It->second.IsFP)
      return reject("an FP value from the last iteration of a while loop");
    // A speculative stage after the first one also runs, with values that
    // are not correct, before the first iterations start. It must not
    // change a value that goes to the next iteration.
    if (It->second.Stage > 0 && isSpeculative(It->second.Stage))
      return reject("a loop value from a speculative stage after the first");
    It->second.Phi = &Phi;
    It->second.Init = Phi.getOperand(LoopIdx == 1 ? 3 : 1).getReg();
    for (MachineInstr &UseMI : MRI.use_nodbg_instructions(Res)) {
      if (UseMI.getParent() == &Loop) {
        if (UseMI.isPHI())
          return reject("a PHI that is used by a PHI");
        // expandWhile copies the first compare of the loop condition to the
        // code after the loop.
        if (!CondLiveOut || &UseMI != ExitChain.front())
          continue;
      }
      // expandWhile gives the code after a while loop the value of the PHI
      // in the last iteration.
      if (!IsWhile || It->second.IsFP)
        return reject("a PHI that is used after the loop");
      It->second.PhiLiveOut = true;
    }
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
  // The rotating predicates after the stage predicates p16 to p(15+N).
  int NextPR = NumStages;
  for (Register Reg : Order) {
    Value &V = Values[Reg];
    if (!analyzeValue(Reg, V))
      return false;
    // A predicate value that only its stage reads stays in a static
    // predicate register. If a later stage reads it, it goes to rotating
    // predicates after the stage predicates. A compare writes 0 if a source
    // is NaT, and chk.s cannot check a predicate: in a while loop, stage L
    // must check the sources of a speculative compare.
    if (V.IsPred) {
      if (V.Phi || V.LiveOut)
        return reject("a predicate value from the last iteration");
      if (V.MaxDist == 0)
        continue;
      if (IsWhile && isSpeculative(V.Stage))
        for (const MachineOperand &MO : V.Def->uses())
          if (MO.isReg() && MO.getReg().isVirtual() &&
              !isReadInLastStage(MO.getReg()))
            return reject("a predicate value whose sources are not checked");
      // The definition and the uses must take a rotating predicate. A
      // speculative compare gets its predicated form with p0 (rewriteBody).
      const TargetRegisterInfo *TRI = MRI.getTargetRegisterInfo();
      unsigned OldIdx;
      unsigned PredOpc = TII.getPredicatedOpcode(*V.Def, OldIdx);
      const TargetRegisterClass *DefRC =
          PredOpc ? TII.getRegClass(TII.get(PredOpc), 0) : nullptr;
      if (!DefRC || !DefRC->contains(IA64::p16))
        return reject("a predicate value that cannot rotate");
      for (MachineOperand &MO : MRI.use_nodbg_operands(Reg)) {
        const TargetRegisterClass *RC =
            MO.getParent()->getRegClassConstraint(MO.getOperandNo(), &TII, TRI);
        if (!RC || !RC->contains(IA64::p16))
          return reject("a predicate value that cannot rotate");
      }
      if (NextPR + V.MaxDist + 1 > NumRotPRs)
        return reject("too many rotating predicates");
      V.RotPR = true;
      V.Rot = NextPR;
      V.Hi = V.MaxDist;
      NextPR += V.MaxDist + 1;
      continue;
    }
    // A general register value that a later iteration reads goes to a
    // rotating register, as an FP value. In a virtual register it would need
    // a copy in each iteration, unless the use comes before the new
    // definition in the kernel; the machine scheduler can change that order.
    // A loop value (a PHI) stays in a virtual register: the recovery code
    // and the steps of a while loop read it.
    if (!V.IsFP && EnableRotatingGRs && !V.Phi && V.MaxDist > 0) {
      int Hi = std::max(V.MaxDist, V.LiveOut ? NumStages - V.Stage : 0);
      if (NumRotGRs + Hi + 1 <= MaxRotGRs) {
        V.RotGR = true;
        V.Hi = Hi;
        V.Rot = NumRotGRs;
        NumRotGRs += Hi + 1;
        continue;
      }
    }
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
                    << " rotating FP registers, " << NumRotGRs
                    << " rotating general registers\n");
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
  Register Init = V.Init;
  if (!Init) {
    Init = MRI.createVirtualRegister(MRI.getRegClass(Reg));
    New.push_back(BuildMI(*EntryBB, EntryBB->getFirstTerminator(), DebugLoc(),
                          TII.get(TargetOpcode::IMPLICIT_DEF), Init));
  }
  Register Prev = makePhi(Init, Reg);
  PrevValue[Reg] = Prev;
  return Prev;
}

/// Make a PHI at the top of the loop: \p Init before the loop, else \p Next
/// from the last iteration of the kernel. Return its result.
Register IA64RotatingExpander::makePhi(Register Init, Register Next) {
  Register Res = MRI.createVirtualRegister(MRI.getRegClass(Next));
  NewPhis.insert(
      BuildMI(Loop, Loop.begin(), DebugLoc(), TII.get(TargetOpcode::PHI), Res)
          .addReg(Init)
          .addMBB(EntryBB)
          .addReg(Next)
          .addMBB(LatchBB));
  return Res;
}

/// Return the value of the general register \p Reg \p Back iterations of
/// the kernel before the value that prevValue gives: a chain of PHIs.
/// Before the loop, each PHI gives the value before the loop.
Register
IA64RotatingExpander::olderValue(Register Reg, int Back,
                                 SmallVectorImpl<MachineInstr *> &New) {
  Register R = prevValue(Reg, New);
  if (Back <= 0)
    return R;
  Register &Cached = OlderValues[{Reg, Back}];
  if (Cached)
    return Cached;
  Register Init = Values.find(Reg)->second.Init;
  for (int I = 0; I < Back; ++I) {
    if (!Init) {
      Init = MRI.createVirtualRegister(MRI.getRegClass(Reg));
      New.push_back(BuildMI(*EntryBB, EntryBB->getFirstTerminator(), DebugLoc(),
                            TII.get(TargetOpcode::IMPLICIT_DEF), Init));
    }
    R = makePhi(Init, R);
  }
  Cached = R;
  return R;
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
  if (V.isRotating())
    return rotReg(V, Dist);
  if (Dist == 0)
    return Reg;
  return Dist == 1 ? prevValue(Reg, New) : olderValue(Reg, Dist - 1, New);
}

/// Map the operands of the body instructions and predicate each one with
/// the predicate of its stage. Return the body in the order of the kernel.
/// Add new instructions out of the loop to \p New. In a while loop, the
/// speculative stages are not predicated and their loads are speculative,
/// and the loop condition goes to the predicate before the one of the last
/// stage.
SmallVector<MachineInstr *, 32>
IA64RotatingExpander::rewriteBody(SmallVectorImpl<MachineInstr *> &New) {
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
    for (MachineOperand &MO : MI->operands()) {
      if (!MO.isReg() || !MO.getReg().isVirtual())
        continue;
      // The loop condition and its parts go to p(15+L).
      if (llvm::is_contained(ExitPreds, MO.getReg())) {
        MO.setReg(IA64::PRRotRegClass.getRegister(NumStages - 2));
        continue;
      }
      if (MO.isDef()) {
        const Value &V = Values.find(MO.getReg())->second;
        if (V.isRotating())
          MO.setReg(rotReg(V, 0));
        continue;
      }
      MO.setReg(mapUse(MO.getReg(), S.Stage, New));
    }
    if (isSpeculative(S.Stage)) {
      if (unsigned Spec =
              IA64InstrInfo::getSpeculativeLoadOpcode(MI->getOpcode()))
        MI->setDesc(TII.get(Spec));
      // Only the predicated form of a compare can write a rotating
      // predicate: p0 makes it run always.
      if (MI->getNumExplicitDefs() == 1 && MI->getOperand(0).isReg() &&
          IA64::PRRotRegClass.contains(MI->getOperand(0).getReg())) {
        unsigned OldIdx;
        unsigned Opc = TII.getPredicatedOpcode(*MI, OldIdx);
        TII.setPredicatedForm(*MI, Opc, OldIdx, MI->getOperand(0).getReg(),
                              IA64::p0);
      }
      continue;
    }
    unsigned OldIdx;
    unsigned Opc = TII.getPredicatedOpcode(*MI, OldIdx);
    assert(Opc && "analyze() accepted an instruction without a predicate");
    // The target of the first compare is 0 when it runs: an or-type
    // compare gives the same result, in the group of the other compares.
    if (OrChain && MI == ExitChain.front())
      Opc = IA64InstrInfo::getPredicatedOrCompareOpcode(MI->getOpcode());
    Register Old;
    if (OldIdx) {
      Register Dst = MI->getOperand(0).getReg();
      Old = Dst.isPhysical() ? Dst : prevValue(Dst, New);
    }
    TII.setPredicatedForm(*MI, Opc, OldIdx, Old,
                          IA64::PRRotRegClass.getRegister(S.Stage));
  }
  return Body;
}

/// Put the instructions of \p Blocks and \p New in the slot index maps, and
/// compute the live intervals of \p Regs and of the registers that these
/// instructions use again.
void IA64RotatingExpander::finishLiveIntervals(
    LiveIntervals &LIS, ArrayRef<MachineBasicBlock *> Blocks,
    ArrayRef<MachineInstr *> New, SetVector<Register> &Regs) {
  for (MachineBasicBlock *MBB : Blocks)
    for (MachineInstr &MI : *MBB) {
      if (!LIS.getSlotIndexes()->hasIndex(MI))
        LIS.InsertMachineInstrInMaps(MI);
      for (const MachineOperand &MO : MI.operands())
        if (MO.isReg() && MO.getReg().isVirtual())
          Regs.insert(MO.getReg());
    }
  for (MachineInstr *MI : New) {
    if (!LIS.getSlotIndexes()->hasIndex(*MI))
      LIS.InsertMachineInstrInMaps(*MI);
    for (const MachineOperand &MO : MI->operands())
      if (MO.isReg() && MO.getReg().isVirtual())
        Regs.insert(MO.getReg());
  }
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
  MachineFunction &MF = *Loop.getParent();
  addRotGRDefs(MF);
  for (unsigned I = 0, E = MF.getInfo<IA64FunctionInfo>()->getRotatingGRs();
       I < E; ++I)
    LIS.removeAllRegUnitsForPhysReg(getIA64StackedGPR(I));
}

void IA64RotatingExpander::expand(LiveIntervals &LIS,
                                  MachineDominatorTree *MDT) {
  if (IsWhile)
    return expandWhile(LIS, MDT);
  MachineFunction &MF = *Loop.getParent();
  MF.getInfo<IA64FunctionInfo>()->setUsesRotatingRegs();
  MF.getInfo<IA64FunctionInfo>()->addRotatingGRs(NumRotGRs);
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
    if (!V.isRotating())
      continue;
    if (V.Phi)
      New.push_back(BuildMI(*Preheader, PI, DL, TII.get(TargetOpcode::COPY),
                            rotReg(V, 1 - V.Stage))
                        .addReg(V.Init));
    if (!V.LiveOut)
      continue;
    Register Out = MRI.createVirtualRegister(MRI.getRegClass(Reg));
    New.push_back(BuildMI(*NewExit, EI, DL, TII.get(TargetOpcode::COPY), Out)
                      .addReg(rotReg(V, NumStages - V.Stage)));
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
  SmallVector<MachineInstr *, 32> Body = rewriteBody(New);

  // The kernel order, and br.ctop in place of br.cloop. The old PHIs and
  // the debug values of the body go away: no register holds the value of
  // one iteration all through the loop.
  for (MachineInstr &MI : llvm::make_early_inc_range(Loop)) {
    if (NewPhis.contains(&MI))
      continue;
    if (MI.isPHI() || MI.isDebugInstr() || MI.isTerminator())
      MI.eraseFromParent();
    else
      MI.removeFromParent();
  }
  for (MachineInstr *MI : Body)
    Loop.insert(Loop.end(), MI);
  BuildMI(&Loop, DL, TII.get(IA64::BR_CTOP)).addMBB(&Loop);

  // A debug value after the loop of a value in rotating registers has no
  // register now.
  for (auto &[Reg, V] : Values)
    if (V.isRotating())
      for (MachineOperand &MO :
           llvm::make_early_inc_range(MRI.use_operands(Reg)))
        if (MO.isDebug())
          MO.setReg(Register());

  finishLiveIntervals(LIS, {&Loop}, New, Regs);
  ++NumRotatingLoops;
}

/// Make a kernel-only while loop with br.wtop.
///
/// The last stage L (NumStages - 1) has the compare. It runs under p(16+L)
/// and writes p(15+L); br.wtop branches on p(15+L). The stages before L are
/// speculative: they run in each iteration of the kernel without a
/// predicate, before the compare of the iteration before tells if their
/// iteration exists, so their loads are ld.s. Before the loop,
/// pr.rot = 0x10000 and ar.ec = L. p16 = 1 lets the first iteration start.
/// In the first L - 1 iterations of the kernel, p(15+L) is 0 and br.wtop
/// decreases ar.ec to 1. When the compare writes 0, ar.ec = 1 and the last
/// stage of the last iteration is complete, so the loop ends.
///
/// An ld.s can write NaT (a deferred fault). If a speculative value that
/// stage L or the code after the loop reads can be NaT, the top of the loop
/// checks it with chk.s under p(16+L), before stage L reads it. If it is
/// NaT, the recovery block runs that iteration again with the plain body
/// and its plain loads, then starts the kernel again from the next
/// iteration, or goes to the exit. No earlier iteration has a stage to
/// finish, because L is the last stage:
///
///   preheader: save pr
///   init:      PHIs (from the preheader and from recovery), ar.ec, pr.rot
///   top:       PHIs; (p16+L) chk.s v, recovery
///   body:      stages 0 to L-1, (p16+L) stage L, (p15+L) br.wtop top
///   kexit:     FP results, clrrrb
///   merge:     PHIs (from kexit and from recovery), restore pr
///   recovery:  clrrrb, the body, br.cond init, br merge
///
/// Recovery needs the values of the loop PHIs for the iteration that it
/// runs again. At the top of the kernel, a value that stage L of the
/// iteration before wrote is in the PHI of its last value. A value that
/// stage 0 wrote is L iterations later: an adds gives its older value, or
/// a chain of PHIs keeps it.
void IA64RotatingExpander::expandWhile(LiveIntervals &LIS,
                                       MachineDominatorTree *MDT) {
  MachineFunction &MF = *Loop.getParent();
  MF.getInfo<IA64FunctionInfo>()->setUsesRotatingRegs();
  MF.getInfo<IA64FunctionInfo>()->addRotatingGRs(NumRotGRs);
  if (NumRotGRs)
    MF.getInfo<IA64FunctionInfo>()->setRotatingGRsMayBeNaT();
  MRI.freezeReservedRegs();
  DebugLoc DL = EndLoop.getDebugLoc();
  SmallVector<MachineInstr *, 16> New;
  // The loop condition is in rotating predicates: compute it again after
  // the loop from the last values (analyzeValue made them live out).
  TII.rematerializeConditionUses(*ExitChain.front(), New);

  SetVector<Register> Regs;
  SmallVector<MachineInstr *, 32> Orig;
  SmallPtrSet<MachineInstr *, 8> OldPhis;
  for (MachineInstr &MI : Loop) {
    if (MI.isPHI())
      OldPhis.insert(&MI);
    for (const MachineOperand &MO : MI.operands())
      if (MO.isReg() && MO.getReg().isVirtual())
        Regs.insert(MO.getReg());
    if (!MI.isDebugInstr())
      LIS.RemoveMachineInstrFromMaps(MI);
    if (!MI.isPHI() && !MI.isDebugInstr() && !MI.isTerminator())
      Orig.push_back(&MI);
  }

  // The values of stage 0 that can be NaT: the results of its loads, and
  // what stage 0 computes from them, also in later iterations.
  DenseSet<Register> MayBeNaT;
  auto ValueOf = [&](Register Reg) {
    MachineInstr *Def = MRI.getVRegDef(Reg);
    if (Def && Def->isPHI() && Def->getParent() == &Loop)
      return Def->getOperand(Def->getOperand(2).getMBB() == &Loop ? 1 : 3)
          .getReg();
    return Reg;
  };
  for (bool Changed = true; Changed;) {
    Changed = false;
    for (MachineInstr *MI : Orig) {
      if (!isSpeculative(Slots[MI].Stage))
        continue;
      bool In = llvm::any_of(MI->uses(), [&](const MachineOperand &MO) {
        return MO.isReg() && MO.getReg().isVirtual() &&
               MayBeNaT.contains(ValueOf(MO.getReg()));
      });
      for (const MachineOperand &MO : MI->defs())
        if ((In || (MI->mayLoad() && MO.getOperandNo() == 0)) &&
            MayBeNaT.insert(MO.getReg()).second)
          Changed = true;
    }
  }
  // The values to check: stage L or the code after the loop reads them.
  const int L = NumStages - 1;
  SmallVector<Register, 4> Checks;
  for (auto &[Reg, V] : Values) {
    // A predicate cannot hold NaT: analyze() made sure that stage L checks
    // the sources of a speculative compare.
    if (V.IsPred || !isSpeculative(V.Stage) || !MayBeNaT.contains(Reg))
      continue;
    bool Read = V.LiveOut;
    for (MachineInstr &UseMI : MRI.use_nodbg_instructions(Reg))
      if (const Slot *U = getSlot(&UseMI))
        Read |= !UseMI.isPHI() && U->Stage == L;
    if (Read)
      Checks.push_back(Reg);
  }
  llvm::sort(Checks);
  bool NeedRecovery = !Checks.empty() || WhileRecoveryTest;

  // The step of a value of stage 0 that is its PHI plus a constant: an adds,
  // or the new address of a post-increment load. Recovery and the code after
  // the loop get the value of one iteration before with an adds. A copy of
  // the value for one iteration more would need a copy in each iteration.
  DenseMap<Register, int64_t> Steps;
  for (auto &[Reg, V] : Values) {
    if (V.Stage != 0 || V.IsFP || !V.Phi)
      continue;
    Register PhiRes = V.Phi->getOperand(0).getReg();
    const MachineInstr &D = *V.Def;
    if (D.getOpcode() == IA64::ADDS && D.getOperand(0).getReg() == Reg &&
        D.getOperand(1).getReg() == PhiRes && D.getOperand(2).isImm())
      Steps[Reg] = D.getOperand(2).getImm();
    else if (IA64InstrInfo::getSpeculativeLoadOpcode(D.getOpcode()) &&
             D.getNumExplicitOperands() == 4 &&
             D.getOperand(1).getReg() == Reg &&
             D.getOperand(2).getReg() == PhiRes && D.getOperand(3).isImm())
      Steps[Reg] = D.getOperand(3).getImm();
  }
  // Return, in a new register, \p Src (a value of \p Reg) minus \p N
  // steps of \p Reg: an adds at \p MBB.
  auto StepBack = [&](MachineBasicBlock &MBB, Register Reg, Register Src,
                      int N) {
    Register R = MRI.createVirtualRegister(MRI.getRegClass(Reg));
    New.push_back(
        BuildMI(MBB, MBB.getFirstTerminator(), DL, TII.get(IA64::ADDS), R)
            .addReg(Src)
            .addImm(-Steps.lookup(Reg) * N));
    return R;
  };

  // The uses after the loop of the values of the body and of the PHIs.
  DenseMap<Register, SmallVector<MachineOperand *, 2>> OutUses;
  auto AddOutUses = [&](Register Reg) {
    for (MachineOperand &MO : MRI.use_operands(Reg))
      if (MO.getParent()->getParent() != &Loop)
        OutUses[Reg].push_back(&MO);
  };
  for (auto &[Reg, V] : Values) {
    if (V.LiveOut)
      AddOutUses(Reg);
    if (V.PhiLiveOut)
      AddOutUses(V.Phi->getOperand(0).getReg());
  }

  // The blocks.
  auto NewBlock = [&](MachineFunction::iterator Where) {
    MachineBasicBlock *MBB = MF.CreateMachineBasicBlock(Loop.getBasicBlock());
    MF.insert(Where, MBB);
    LIS.insertMBBInMaps(MBB);
    return MBB;
  };
  MachineBasicBlock *Init = nullptr, *Body = &Loop, *Recovery = nullptr;
  if (NeedRecovery) {
    Init = NewBlock(Loop.getIterator());
    Body = NewBlock(std::next(Loop.getIterator()));
  }
  MachineBasicBlock *KExit = NewBlock(std::next(Body->getIterator()));
  MachineBasicBlock *Merge =
      NeedRecovery ? NewBlock(std::next(KExit->getIterator())) : KExit;
  if (NeedRecovery)
    Recovery = NewBlock(MF.end());
  EntryBB = NeedRecovery ? Init : Preheader;
  LatchBB = Body;

  // The edges.
  if (NeedRecovery) {
    Preheader->ReplaceUsesOfBlockWith(&Loop, Init);
    Init->addSuccessor(&Loop);
    Loop.replaceSuccessor(&Loop, Body);
    Loop.replaceSuccessor(Exit, Recovery);
    Body->addSuccessor(&Loop);
    Body->addSuccessor(KExit);
    KExit->addSuccessor(Merge);
    Recovery->addSuccessor(Init);
    Recovery->addSuccessor(Merge);
  } else {
    Loop.replaceSuccessor(Exit, KExit);
  }
  Merge->addSuccessor(Exit);
  Exit->replacePhiUsesWith(&Loop, Merge);

  // Before the loop: save pr once. Each start of the kernel: ar.ec and
  // pr.rot.
  Register SavedPR = MRI.createVirtualRegister(&IA64::GRRegClass);
  New.push_back(BuildMI(*Preheader, Preheader->getFirstTerminator(), DL,
                        TII.get(IA64::SPILL_ALL_PREDICATES_TO_GR), SavedPR));
  MachineBasicBlock::iterator PI = EntryBB->getFirstTerminator();
  Register EC = MRI.createVirtualRegister(&IA64::GRRegClass);
  New.push_back(
      BuildMI(*EntryBB, PI, DL, TII.get(IA64::MOVSIMM14), EC).addImm(L));
  New.push_back(
      BuildMI(*EntryBB, PI, DL, TII.get(IA64::MOV_TO_AR_EC)).addReg(EC));
  New.push_back(BuildMI(*EntryBB, PI, DL, TII.get(IA64::MOV_TO_PR_ROT_P16)));

  // Recovery: new registers for the copy of the body, and the PHIs in the
  // init block that start the kernel again with its values.
  DenseMap<Register, Register> Copy;
  // The values of the loop PHIs for the iteration that recovery runs.
  DenseMap<Register, Register> PhiValue;
  if (NeedRecovery) {
    for (MachineInstr *MI : Orig)
      for (const MachineOperand &MO : MI->defs())
        Copy[MO.getReg()] =
            MRI.createVirtualRegister(MRI.getRegClass(MO.getReg()));
    for (auto &[Reg, V] : Values) {
      if (!V.Phi)
        continue;
      Register Start = MRI.createVirtualRegister(MRI.getRegClass(Reg));
      New.push_back(
          BuildMI(*Init, Init->begin(), DL, TII.get(TargetOpcode::PHI), Start)
              .addReg(V.Init)
              .addMBB(Preheader)
              .addReg(Copy[Reg])
              .addMBB(Recovery));
      V.Init = Start;
    }
  }

  // The checks, and the recovery code.
  if (NeedRecovery) {
    MachineBasicBlock::iterator TI = Loop.end();
    for (Register Reg : Checks) {
      bool IsFP = Values[Reg].IsFP;
      // The value of the iteration at stage L. A general register value of
      // stage S in a virtual register is L - 1 - S iterations before the
      // last one.
      const Value &V = Values[Reg];
      Register Prev = V.isRotating() ? mapUse(Reg, L, New)
                                     : olderValue(Reg, L - 1 - V.Stage, New);
      BuildMI(Loop, TI, DL, TII.get(IsFP ? IA64::CHK_S_FR : IA64::CHK_S_GR))
          .addReg(IA64::PRRotRegClass.getRegister(L))
          .addReg(Prev)
          .addMBB(Recovery);
    }
    if (WhileRecoveryTest) {
      // ld8.s from address 0 gives NaT.
      Register NaT = MRI.createVirtualRegister(&IA64::GRRegClass);
      New.push_back(BuildMI(*Init, Init->getFirstTerminator(), DL,
                            TII.get(IA64::LD8_S), NaT)
                        .addReg(IA64::r0));
      BuildMI(Loop, TI, DL, TII.get(IA64::CHK_S_GR))
          .addReg(IA64::PRRotRegClass.getRegister(L))
          .addReg(NaT)
          .addMBB(Recovery);
    }
    // The values of the loop PHIs for the iteration that recovery runs.
    New.push_back(BuildMI(Recovery, DL, TII.get(IA64::CLRRRB)));
    for (auto &[Reg, V] : Values) {
      if (!V.Phi)
        continue;
      // The last value of stage S is L - S iterations after it.
      Register R = prevValue(Reg, New);
      if (V.Stage < L)
        R = Steps.count(Reg) ? StepBack(*Recovery, Reg, R, L - V.Stage)
                             : olderValue(Reg, L - V.Stage, New);
      PhiValue[V.Phi->getOperand(0).getReg()] = R;
    }
    for (MachineInstr *MI : Orig) {
      MachineInstr *C = MF.CloneMachineInstr(MI);
      Recovery->insert(Recovery->end(), C);
      New.push_back(C);
      for (MachineOperand &MO : C->operands()) {
        if (!MO.isReg() || !MO.getReg().isVirtual())
          continue;
        Register Reg = MO.getReg();
        if (MO.isDef()) {
          MO.setReg(Copy[Reg]);
          continue;
        }
        MO.setIsKill(false);
        if (Register R = Copy.lookup(Reg))
          MO.setReg(R);
        else if (Register R = PhiValue.lookup(Reg))
          MO.setReg(R);
      }
    }
    New.push_back(BuildMI(Recovery, DL, TII.get(IA64::BRCOND_NOTCALL))
                      .addReg(Copy[ExitCmp->getOperand(0).getReg()])
                      .addMBB(Init));
    New.push_back(
        BuildMI(Recovery, DL, TII.get(IA64::BR_NOTCALL)).addMBB(Merge));
  }

  // Give the uses after the loop of \p Reg the value \p Kernel from the
  // kernel, or \p Rec from recovery.
  auto SetOut = [&](Register Reg, Register Kernel, Register Rec) {
    Register Out = Kernel;
    if (NeedRecovery) {
      Out = MRI.createVirtualRegister(MRI.getRegClass(Reg));
      New.push_back(
          BuildMI(*Merge, Merge->begin(), DL, TII.get(TargetOpcode::PHI), Out)
              .addReg(Kernel)
              .addMBB(KExit)
              .addReg(Rec)
              .addMBB(Recovery));
    }
    for (MachineOperand *MO : OutUses[Reg])
      MO->setReg(Out);
    Regs.insert(Out);
  };

  // The values after the loop: from the kernel (the last iteration whose
  // stage 1 ran), or from recovery.
  for (auto &[Reg, V] : Values) {
    if (V.PhiLiveOut) {
      // The value of the PHI in the last iteration is the value of Reg one
      // iteration before it.
      Register Res = V.Phi->getOperand(0).getReg();
      Register Kernel = Steps.count(Reg)
                            ? StepBack(*KExit, Reg, Reg, L - V.Stage + 1)
                            : olderValue(Reg, L - V.Stage, New);
      SetOut(Res, Kernel, PhiValue.lookup(Res));
    }
    if (!V.LiveOut)
      continue;
    Register Kernel;
    if (V.isRotating()) {
      Kernel = MRI.createVirtualRegister(MRI.getRegClass(Reg));
      New.push_back(BuildMI(KExit, DL, TII.get(TargetOpcode::COPY), Kernel)
                        .addReg(rotReg(V, NumStages - V.Stage)));
    } else if (V.Stage < L) {
      // The kernel ran stage S of L - S iterations after the last one.
      Kernel = Steps.count(Reg) ? StepBack(*KExit, Reg, Reg, L - V.Stage)
                                : olderValue(Reg, L - 1 - V.Stage, New);
    } else {
      Kernel = Reg;
    }
    SetOut(Reg, Kernel, Copy.lookup(Reg));
  }
  // After the loop: set the rotating register bases to zero, then give back
  // p16-p63 (pr names the rotated predicates).
  New.push_back(BuildMI(KExit, DL, TII.get(IA64::CLRRRB)));
  New.push_back(
      BuildMI(Merge, DL, TII.get(IA64::FILL_ROTATING_PREDICATES_FROM_GR))
          .addReg(SavedPR));
  if (Merge->getNextNode() != Exit)
    New.push_back(BuildMI(Merge, DL, TII.get(IA64::BR_NOTCALL)).addMBB(Exit));

  // The kernel: the top keeps the new PHIs and the checks. The old PHIs,
  // terminators and debug values go away.
  SmallVector<MachineInstr *, 32> Kernel = rewriteBody(New);
  for (MachineInstr &MI : llvm::make_early_inc_range(Loop)) {
    if (llvm::is_contained(Kernel, &MI))
      MI.removeFromParent();
    else if (OldPhis.contains(&MI) || MI.isDebugInstr() ||
             (MI.isTerminator() && MI.getOpcode() != IA64::CHK_S_GR &&
              MI.getOpcode() != IA64::CHK_S_FR))
      MI.eraseFromParent();
  }
  for (MachineInstr *MI : Kernel)
    Body->insert(Body->end(), MI);
  BuildMI(Body, DL, TII.get(IA64::BR_WTOP))
      .addReg(IA64::PRRotRegClass.getRegister(L - 1))
      .addMBB(&Loop);

  // A debug value after the loop of a value in rotating registers has no
  // register now.
  for (auto &[Reg, V] : Values)
    if (V.isRotating())
      for (MachineOperand &MO :
           llvm::make_early_inc_range(MRI.use_operands(Reg)))
        if (MO.isDebug())
          MO.setReg(Register());

  SmallVector<MachineBasicBlock *, 4> Blocks = {&Loop};
  if (Body != &Loop)
    Blocks.push_back(Body);
  finishLiveIntervals(LIS, Blocks, New, Regs);
  if (MDT)
    MDT->recalculate(MF);
  ++NumRotatingLoops;
  ++NumWhileLoops;
}
