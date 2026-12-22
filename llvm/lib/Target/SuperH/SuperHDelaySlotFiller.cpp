//===-- SuperHDelaySlotFiller.cpp - Fill SuperH delay slots ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This pass puts an instruction into the delay slot of each delayed branch
// (bra, braf, jmp, bsr, bsrf, jsr, rts, rte, bt/s, bf/s). It moves an earlier
// independent instruction of the same block into the slot. If it finds no
// such instruction, it puts a nop into the slot. The branch and its slot
// instruction become one bundle. On the SH-2A, a jsr or an rts with no
// useful slot instruction becomes jsr/n or rts/n, which has no slot.
//
// The pass runs after the constant island pass. A move removes one
// instruction from in front of the branch and the island pass counted a nop
// for each empty slot, so the pass can only make the code shorter. The
// island pass keeps a margin for the alignment changes that this causes.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/SuperHBaseInfo.h"
#include "SuperH.h"
#include "SuperHInstrInfo.h"
#include "SuperHSubtarget.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineInstrBundle.h"
#include "llvm/Support/CommandLine.h"

using namespace llvm;

#define DEBUG_TYPE "superh-delay-slot-filler"

STATISTIC(NumFilled, "Number of delay slots filled with useful instructions");
STATISTIC(NumNops, "Number of delay slots filled with nop");
STATISTIC(NumNoDelay, "Number of jsr and rts changed to jsr/n and rts/n");

static cl::opt<bool>
    DisableDelaySlotFiller("disable-superh-delay-slot-filler", cl::init(false),
                           cl::Hidden,
                           cl::desc("Put a nop into each SuperH delay slot"));

static cl::opt<unsigned> SearchWindow(
    "superh-delay-slot-window", cl::init(16), cl::Hidden,
    cl::desc("The number of instructions to examine for each delay slot"));

namespace {

/// Fills the delay slots of the delayed branches of a function.
class SuperHDelaySlotFiller : public MachineFunctionPass {
public:
  static char ID;

  /// Makes the pass.
  SuperHDelaySlotFiller() : MachineFunctionPass(ID) {}

  /// Returns the name of the pass.
  StringRef getPassName() const override { return "SuperH delay slot filler"; }

  /// Fills each delay slot of the function.
  bool runOnMachineFunction(MachineFunction &MF) override;

  /// Tells that the pass needs no virtual registers.
  MachineFunctionProperties getRequiredProperties() const override {
    return MachineFunctionProperties().setNoVRegs();
  }

private:
  const SuperHInstrInfo *TII = nullptr;
  const TargetRegisterInfo *TRI = nullptr;

  /// Fills the delay slot of the branch Br. Returns true.
  bool fillSlot(MachineBasicBlock &MBB, MachineBasicBlock::iterator Br);

  /// Finds an instruction in front of Br that can go into its slot.
  /// Returns MBB.end() if there is no such instruction.
  MachineBasicBlock::iterator findCandidate(MachineBasicBlock &MBB,
                                            MachineBasicBlock::iterator Br);

  /// Returns true if MI is permitted in a delay slot.
  bool isSlotSafe(const MachineInstr &MI) const;

  /// Returns true if executing B before A can change the result.
  /// The check uses register and memory dependences.
  bool depends(const MachineInstr &A, const MachineInstr &B) const;

  /// Returns true if MI cannot go into the delay slot of Br because of a
  /// register that Br reads or writes.
  bool conflictsWithBranch(const MachineInstr &MI,
                           const MachineInstr &Br) const;
};

} // end anonymous namespace

char SuperHDelaySlotFiller::ID = 0;

INITIALIZE_PASS(SuperHDelaySlotFiller, DEBUG_TYPE, "SuperH delay slot filler",
                false, false)

/// Makes the delay slot filler pass.
FunctionPass *llvm::createSuperHDelaySlotFillerPass() {
  return new SuperHDelaySlotFiller();
}

/// Returns true if MI is permitted in a delay slot. The hardware refuses
/// branches and PC-relative instructions there (the NoDelaySlot flag). The
/// pass also keeps out pseudos, frame-related labels, inline asm and
/// instructions with side effects, and instructions longer than 2 bytes.
bool SuperHDelaySlotFiller::isSlotSafe(const MachineInstr &MI) const {
  if (MI.isPseudo() || MI.isInlineAsm() || MI.isCall() || MI.isBranch() ||
      MI.isReturn() || MI.isBundled() || MI.isPosition() ||
      MI.isCFIInstruction() || MI.isDebugInstr() || MI.isImplicitDef() ||
      MI.isKill())
    return false;
  const MCInstrDesc &Desc = MI.getDesc();
  if (SHII::isNoDelaySlot(Desc) || Desc.hasDelaySlot())
    return false;
  if (MI.hasUnmodeledSideEffects() || MI.hasOrderedMemoryRef())
    return false;
  return TII->getInstSizeInBytes(MI) == 2;
}

/// Returns true if A and B use registers in an order that a swap changes,
/// or if they access memory in an order that a swap can change. A
/// register that one instruction writes and the other reads or writes is a
/// dependence.
bool SuperHDelaySlotFiller::depends(const MachineInstr &A,
                                    const MachineInstr &B) const {
  if ((A.mayStore() && (B.mayLoad() || B.mayStore())) ||
      (B.mayStore() && A.mayLoad()))
    return true;
  for (const MachineOperand &MA : A.operands()) {
    if (MA.isRegMask()) {
      for (const MachineOperand &MB : B.operands())
        if (MB.isReg() && MB.getReg() && MA.clobbersPhysReg(MB.getReg()))
          return true;
      continue;
    }
    if (!MA.isReg() || !MA.getReg())
      continue;
    for (const MachineOperand &MB : B.operands()) {
      if (MB.isRegMask()) {
        if (MB.clobbersPhysReg(MA.getReg()))
          return true;
        continue;
      }
      if (!MB.isReg() || !MB.getReg())
        continue;
      if (!MA.isDef() && !MB.isDef())
        continue;
      if (TRI->regsOverlap(MA.getReg(), MB.getReg()))
        return true;
    }
  }
  return false;
}

/// Returns true if MI cannot go into the delay slot of Br. The branch
/// reads its own registers (the target register of jmp and jsr, T for
/// bt/s, PR for rts) before the slot instruction executes, so MI must not
/// write them. A call writes PR, so MI must not use PR. The registers that
/// lowering adds to the branch (the arguments of a call, the return value
/// of rts) are not a conflict: the slot instruction executes before the
/// control transfer, so the callee or the caller sees its result.
bool SuperHDelaySlotFiller::conflictsWithBranch(const MachineInstr &MI,
                                                const MachineInstr &Br) const {
  // rts reads PR, but its description does not say so.
  if (Br.getOpcode() == SH::RTS && MI.modifiesRegister(SH::PR, TRI))
    return true;
  const MCInstrDesc &Desc = Br.getDesc();
  for (const MachineOperand &BO : Br.operands()) {
    if (!BO.isReg() || !BO.getReg())
      continue;
    MCRegister Reg = BO.getReg().asMCReg();
    if (BO.isImplicit()) {
      ArrayRef<MCPhysReg> Fixed =
          BO.isDef() ? Desc.implicit_defs() : Desc.implicit_uses();
      if (!is_contained(Fixed, Reg))
        continue;
    }
    for (const MachineOperand &MO : MI.operands()) {
      if (!MO.isReg() || !MO.getReg())
        continue;
      if ((MO.isDef() || BO.isDef()) && TRI->regsOverlap(MO.getReg(), Reg))
        return true;
    }
  }
  return false;
}

/// Finds an instruction in front of Br that can go into its slot. The
/// search walks back over at most SearchWindow instructions. It stops at a
/// label, a CFI instruction, a call, a branch, a bundle and inline asm,
/// because
/// moving an instruction across them changes their meaning. The candidate
/// must not depend on Br or on any instruction between it and Br.
MachineBasicBlock::iterator
SuperHDelaySlotFiller::findCandidate(MachineBasicBlock &MBB,
                                     MachineBasicBlock::iterator Br) {
  SmallVector<MachineInstr *, 16> Between;
  unsigned Seen = 0;
  for (MachineBasicBlock::iterator I = Br; I != MBB.begin();) {
    --I;
    MachineInstr &MI = *I;
    if (MI.isDebugInstr())
      continue;
    if (++Seen > SearchWindow)
      break;
    // An instruction may not move over another branch: a conditional
    // branch in front of an unconditional one leaves on a path that must
    // still execute it.
    if (MI.isPosition() || MI.isCFIInstruction() || MI.isCall() ||
        MI.isBranch() || MI.isTerminator() || MI.isInlineAsm() ||
        MI.isBundled() || MI.hasUnmodeledSideEffects() || MI.hasDelaySlot())
      break;
    bool Safe = isSlotSafe(MI) && !conflictsWithBranch(MI, *Br);
    if (Safe)
      for (MachineInstr *Later : Between)
        if (depends(MI, *Later)) {
          Safe = false;
          break;
        }
    if (Safe)
      return I;
    Between.push_back(&MI);
  }
  return MBB.end();
}

/// Fills the delay slot of the branch Br. The pass moves the candidate to
/// the position after Br, or it puts a nop there. Then it bundles the two
/// instructions. Kill flags on registers that the moved instruction reads
/// become wrong, so the pass clears them on the instructions it skips.
bool SuperHDelaySlotFiller::fillSlot(MachineBasicBlock &MBB,
                                     MachineBasicBlock::iterator Br) {
  MachineBasicBlock::iterator Slot = MBB.end();
  if (!DisableDelaySlotFiller)
    Slot = findCandidate(MBB, Br);

  MachineBasicBlock::iterator After = std::next(Br);
  if (Slot != MBB.end()) {
    MachineInstr &Moved = *Slot;
    for (MachineBasicBlock::iterator I = std::next(Slot); I != After; ++I)
      for (const MachineOperand &MO : Moved.uses())
        if (MO.isReg() && MO.getReg())
          I->clearRegisterKills(MO.getReg(), TRI);
    MBB.splice(After, &MBB, Slot);
    Slot = std::prev(After);
    // The branch reads the registers that the slot instruction writes
    // (the return value of rts, the arguments of jsr) only after the slot
    // instruction. In the bundle the slot instruction comes second, so
    // remove those implicit uses from the branch.
    for (unsigned I = Br->getNumOperands(); I-- != 0;) {
      const MachineOperand &BO = Br->getOperand(I);
      if (!BO.isReg() || !BO.isImplicit() || BO.isDef() || !BO.getReg())
        continue;
      if (Moved.modifiesRegister(BO.getReg(), TRI))
        Br->removeOperand(I);
    }
    ++NumFilled;
  } else {
    // The SH-2A has jsr/n and rts/n: a call and a return without a delay
    // slot. They take the place of a jsr or an rts with a nop.
    if (Br->getMF()->getSubtarget<SuperHSubtarget>().hasSH2A() &&
        (Br->getOpcode() == SH::JSR || Br->getOpcode() == SH::RTS)) {
      Br->setDesc(TII->get(Br->getOpcode() == SH::JSR ? SH::JSRN : SH::RTSN));
      ++NumNoDelay;
      return true;
    }
    Slot = BuildMI(MBB, After, Br->getDebugLoc(), TII->get(SH::NOP));
    ++NumNops;
  }
  MIBundleBuilder(MBB, Br, std::next(Slot));
  return true;
}

/// Fills each delay slot of the function. A branch that is already bundled
/// (for example the long-branch sequence of the island pass) keeps its
/// slot instruction.
bool SuperHDelaySlotFiller::runOnMachineFunction(MachineFunction &MF) {
  const SuperHSubtarget &STI = MF.getSubtarget<SuperHSubtarget>();
  // SHmedia branches have no delay slot.
  if (STI.inSHmedia())
    return false;
  TII = STI.getInstrInfo();
  TRI = STI.getRegisterInfo();

  bool Changed = false;
  for (MachineBasicBlock &MBB : MF) {
    for (MachineBasicBlock::iterator I = MBB.begin(), E = MBB.end(); I != E;
         ++I) {
      if (!I->hasDelaySlot() || I->isBundledWithSucc())
        continue;
      Changed |= fillSlot(MBB, I);
    }
  }
  return Changed;
}
