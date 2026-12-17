//===-- IA64Subtarget.cpp - IA64 Subtarget Information --------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the IA64 specific subclass of TargetSubtargetInfo.
//
//===----------------------------------------------------------------------===//

#include "IA64Subtarget.h"
#include "IA64.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/CodeGen/ScheduleDAGInstrs.h"
#include "llvm/CodeGen/ScheduleDAGMutation.h"
#include "llvm/MC/TargetRegistry.h"

using namespace llvm;

#define DEBUG_TYPE "ia64-subtarget"

#define GET_SUBTARGETINFO_TARGET_DESC
#define GET_SUBTARGETINFO_CTOR
#include "IA64GenSubtargetInfo.inc"

void IA64Subtarget::anchor() {}

/// Return \p CPU, or "generic" when it is empty, so that the subtarget uses
/// the scheduling model of the generic processor (Itanium 2).
static StringRef cpuOrGeneric(StringRef CPU) {
  return CPU.empty() ? StringRef("generic") : CPU;
}

IA64Subtarget::IA64Subtarget(const Triple &TT, StringRef CPU, StringRef TuneCPU,
                             StringRef FS, const TargetMachine &TM)
    : IA64GenSubtargetInfo(TT, cpuOrGeneric(CPU),
                           cpuOrGeneric(TuneCPU.empty() ? CPU : TuneCPU), FS),
      FrameLowering(), InstrInfo(*this), TLInfo(TM, *this) {}

namespace {
/// The pipeliner joins a PHI to the instruction that writes its value for the
/// next iteration by an anti dependence with latency 1. So a recurrence such as
/// 's = fma(a, b, s)' looks like 1 cycle, but the next fma can only start when
/// the result is ready (4 cycles). This mutation gives each such edge the
/// latency of the instruction that writes the value, so that the recurrence
/// limit of the initiation interval is correct.
class IA64LoopCarriedLatency : public ScheduleDAGMutation {
public:
  /// Set the latency of the edges from a PHI to the writer of its next value.
  void apply(ScheduleDAGInstrs *DAG) override {
    const TargetSchedModel *SM = DAG->getSchedModel();
    for (SUnit &SU : DAG->SUnits) {
      MachineInstr *MI = SU.getInstr();
      if (!MI || MI->isPHI())
        continue;
      // updatePhiDependences adds the edge as an anti dependence from the
      // PHI to the instruction that writes the value of the next iteration.
      for (SDep &Pred : SU.Preds) {
        SUnit *PhiSU = Pred.getSUnit();
        MachineInstr *PhiMI = PhiSU->getInstr();
        if (Pred.getKind() != SDep::Anti || !PhiMI || !PhiMI->isPHI())
          continue;
        // The latency of the result that the PHI gets: the new address of
        // a post-increment load is ready long before the loaded value.
        int DefIdx = MI->findRegisterDefOperandIdx(Pred.getReg(), nullptr);
        if (DefIdx < 0)
          continue;
        unsigned Latency = SM->computeOperandLatency(MI, DefIdx, nullptr, 0);
        if (Latency <= 1)
          continue;
        // Change the edge on both of its ends.
        for (SDep &Succ : PhiSU->Succs)
          if (Succ.getSUnit() == &SU && Succ.getKind() == SDep::Anti &&
              Succ.getReg() == Pred.getReg())
            Succ.setLatency(Latency);
        Pred.setLatency(Latency);
      }
    }
  }
};

/// A loop condition can be a compare and then parallel compares (cmp.and,
/// cmp.or) to the same predicate: the parallel compare reads the predicate
/// as its old value. The pipeliner must keep the chain in one stage, because
/// a predicate does not go from one stage to the next. This mutation gives
/// the edges of the chain the latency 0. The stop pass then puts a stop
/// between the plain compare and the parallel compare.
class IA64ParallelCompareChain : public ScheduleDAGMutation {
public:
  /// Set the latency of the edges from a compare to the parallel compare
  /// that reads its predicate.
  void apply(ScheduleDAGInstrs *DAG) override {
    for (SUnit &SU : DAG->SUnits) {
      MachineInstr *MI = SU.getInstr();
      if (!MI || IA64::getParCmpType(MI->getDesc()) == IA64::ParCmpNone ||
          !MI->getOperand(0).isReg() || !MI->getOperand(0).isTied())
        continue;
      // The old value of the predicate.
      Register Old = MI->getOperand(MI->findTiedOperandIdx(0)).getReg();
      for (SDep &Pred : SU.Preds) {
        if (Pred.getKind() != SDep::Data || Pred.getReg() != Old)
          continue;
        for (SDep &Succ : Pred.getSUnit()->Succs)
          if (Succ.getSUnit() == &SU && Succ.getKind() == SDep::Data &&
              Succ.getReg() == Pred.getReg())
            Succ.setLatency(0);
        Pred.setLatency(0);
      }
    }
  }
};
} // end anonymous namespace

void IA64Subtarget::getSMSMutations(
    std::vector<std::unique_ptr<ScheduleDAGMutation>> &Mutations) const {
  Mutations.push_back(std::make_unique<IA64LoopCarriedLatency>());
  Mutations.push_back(std::make_unique<IA64ParallelCompareChain>());
}

void IA64Subtarget::adjustSchedDependency(
    SUnit *Def, int DefOpIdx, SUnit *Use, int UseOpIdx, SDep &Dep,
    const TargetSchedModel *SchedModel) const {
  if (Dep.getKind() != SDep::Data || UseOpIdx < 1 || !Use->isInstr())
    return;
  unsigned Opc = Use->getInstr()->getOpcode();
  const IA64::IA64PredForm *F = IA64::getPredFormByPred(Opc);
  if ((F && F->OldIdx && unsigned(UseOpIdx) == F->OldIdx) ||
      ((Opc == IA64::CMOV || Opc == IA64::CFMOV) && UseOpIdx == 1))
    Dep.setLatency(0);
  // Parallel compares of one type can write the same target in one group:
  // the old value (operand 1) does not wait for the compare before.
  IA64::ParCmpType PT = IA64::getParCmpType(Use->getInstr()->getDesc());
  if (PT != IA64::ParCmpNone && UseOpIdx == 1 && Def->isInstr() &&
      IA64::getParCmpType(Def->getInstr()->getDesc()) == PT)
    Dep.setLatency(0);
}
