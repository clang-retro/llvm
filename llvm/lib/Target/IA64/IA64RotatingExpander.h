//===-- IA64RotatingExpander.h - Kernel-only loops with rotation -*- C++
//-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// IA64RotatingExpander makes a software-pipelined loop from a modulo
// schedule, with the rotating registers of IA-64. See the .cpp file.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_IA64_IA64ROTATINGEXPANDER_H
#define LLVM_LIB_TARGET_IA64_IA64ROTATINGEXPANDER_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SetVector.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/CodeGen/Register.h"

namespace llvm {

class IA64InstrInfo;
class LiveIntervals;
class MachineFunction;
class MachineBasicBlock;
class MachineDominatorTree;
class MachineInstr;
class MachineRegisterInfo;

class IA64RotatingExpander {
public:
  /// The place of an instruction in the modulo schedule.
  struct Slot {
    int Stage;      // The stage: the cycle divided by II.
    int Offset;     // The cycle in the kernel: the cycle modulo II.
    unsigned Order; // The order of the instruction in the schedule.
  };

private:
  /// A value that the loop body defines.
  struct Value {
    MachineInstr *Def = nullptr;
    int Stage = 0;
    bool IsFP = false;
    // A predicate value. If a later stage reads it, it is in a rotating
    // predicate after the stage predicates (RotPR).
    bool IsPred = false;
    bool RotPR = false;
    bool LiveOut = false;
    // The PHI of the loop that gets this value from the last iteration, and
    // its value before the loop.
    MachineInstr *Phi = nullptr;
    Register Init;
    // In a while loop: the code after the loop reads the result of Phi.
    bool PhiLiveOut = false;
    // A general register value in a rotating register (r32 and up).
    bool RotGR = false;
    // The most iterations of the kernel between the definition and a use in
    // the loop.
    int MaxDist = 0;
    // For an FP value or RotGR: the rotating register that the definition
    // writes, and the lowest and highest offsets from it that hold the value.
    int Rot = 0;
    int Lo = 0;
    int Hi = 0;

    /// Return true if the value is in rotating registers.
    bool isRotating() const { return IsFP || RotGR || RotPR; }
  };

  MachineBasicBlock &Loop;
  MachineInstr &EndLoop;
  const IA64InstrInfo &TII;
  MachineRegisterInfo &MRI;
  int II;
  int NumStages;
  DenseMap<MachineInstr *, Slot> Slots;
  DenseMap<Register, Value> Values;
  MachineBasicBlock *Preheader = nullptr;
  MachineBasicBlock *Exit = nullptr;
  // True for a while loop (br.wtop): see expandWhile.
  bool IsWhile;
  // For a while loop: the compare that gives the loop condition (the last
  // of ExitChain), and the compare and parallel compares that compute it.
  MachineInstr *ExitCmp = nullptr;
  SmallVector<MachineInstr *, 4> ExitChain;
  // The predicates that ExitChain writes.
  SmallVector<Register, 4> ExitPreds;
  // The code after the loop reads the result of the first instruction of
  // ExitChain.
  bool CondLiveOut = false;
  // The loop condition is an "or" of compares, and its first compare can be
  // a parallel compare: then all of the compares go in one instruction
  // group.
  bool OrChain = false;
  // The number of rotating general registers of the loop.
  int NumRotGRs = 0;
  // The blocks that the PHIs of the loop name: the block before the loop
  // and the block with the loop branch.
  MachineBasicBlock *EntryBB = nullptr;
  MachineBasicBlock *LatchBB = nullptr;
  // The new PHIs: the value of a general register in the last iteration.
  DenseMap<Register, Register> PrevValue;
  /// The PHIs that makePhi made.
  SmallPtrSet<MachineInstr *, 8> NewPhis;
  /// The PHI chains that olderValue made, by register and distance.
  DenseMap<std::pair<Register, int>, Register> OlderValues;

  bool analyzeValue(Register Reg, Value &V);
  /// Return the rotating register at offset \p Off from the one that the
  /// definition of \p V writes.
  MCRegister rotReg(const Value &V, int Off) const;
  /// Return true if stage L or the code after the loop reads the loop value
  /// \p Reg (or the PHI result of its value), so that a while loop checks it
  /// for NaT.
  bool isReadInLastStage(Register Reg) const;
  /// Add implicit definitions of all of the rotating general registers of
  /// \p MF to each instruction that renames them (br.ctop, br.wtop and
  /// clrrrb). The rotating area of the function is the largest area of its
  /// loops, and each of these instructions renames all of it.
  void addRotGRDefs(MachineFunction &MF) const;
  /// Return true if an instruction after the loop reads \p Reg.
  bool hasUseAfterLoop(Register Reg) const;
  Register prevValue(Register Reg, SmallVectorImpl<MachineInstr *> &New);
  Register mapUse(Register Reg, int UseStage,
                  SmallVectorImpl<MachineInstr *> &New);
  Register makePhi(Register Init, Register Next);
  Register olderValue(Register Reg, int Back,
                      SmallVectorImpl<MachineInstr *> &New);
  /// Return true if the stage \p Stage of a while loop is speculative: it
  /// runs before the loop condition of its iteration.
  bool isSpeculative(int Stage) const {
    return IsWhile && Stage < NumStages - 1;
  }
  bool analyzeWhileInstr(MachineInstr &MI, const Slot &S);
  SmallVector<MachineInstr *, 32>
  rewriteBody(SmallVectorImpl<MachineInstr *> &New);
  void finishLiveIntervals(LiveIntervals &LIS,
                           ArrayRef<MachineBasicBlock *> Blocks,
                           ArrayRef<MachineInstr *> New,
                           SetVector<Register> &Regs);
  void expandWhile(LiveIntervals &LIS, MachineDominatorTree *MDT);

public:
  /// Make an expander for the single-block loop \p Loop that ends with the
  /// br.cloop \p EndLoop. \p Slots gives the place of each instruction of
  /// the loop body in a schedule with \p NumStages stages and the initiation
  /// interval \p II. If \p IsWhile, the loop is a while loop that ends with
  /// a br.cond on a compare in the loop (\p EndLoop).
  IA64RotatingExpander(MachineBasicBlock &Loop, MachineInstr &EndLoop,
                       const IA64InstrInfo &TII, int II, int NumStages,
                       DenseMap<MachineInstr *, Slot> Slots,
                       bool IsWhile = false);

  /// Return true if the loop can become a kernel-only loop with rotating
  /// registers.
  bool analyze();

  /// Return the place of \p MI in the schedule, or null.
  const Slot *getSlot(MachineInstr *MI) const {
    auto It = Slots.find(MI);
    return It == Slots.end() ? nullptr : &It->second;
  }

  /// Change the loop into a kernel-only loop. analyze() must be true. Keep
  /// \p LIS and \p MDT (if not null) correct.
  void expand(LiveIntervals &LIS, MachineDominatorTree *MDT);
};

} // end namespace llvm

#endif // LLVM_LIB_TARGET_IA64_IA64ROTATINGEXPANDER_H
