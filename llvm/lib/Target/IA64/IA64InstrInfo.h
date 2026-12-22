//===- IA64InstrInfo.h - IA64 Instruction Information -----------*- C++ -*-===//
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

#ifndef LLVM_LIB_TARGET_IA64_IA64INSTRINFO_H
#define LLVM_LIB_TARGET_IA64_IA64INSTRINFO_H

#include "IA64RegisterInfo.h"
#include "llvm/CodeGen/TargetInstrInfo.h"

#define GET_INSTRINFO_HEADER
#include "IA64GenInstrInfo.inc"

namespace llvm {

class IA64Subtarget;

class IA64InstrInfo : public IA64GenInstrInfo {
  const IA64RegisterInfo RI;
  virtual void anchor();

public:
  explicit IA64InstrInfo(const IA64Subtarget &ST);

  /// getRegisterInfo - TargetInstrInfo is a superset of MRegister info. As
  /// such, whenever a client has an instance of instruction info, it should
  /// always be able to get register info as well (through this method).
  const IA64RegisterInfo &getRegisterInfo() const { return RI; }

  void copyPhysReg(MachineBasicBlock &MBB, MachineBasicBlock::iterator I,
                   const DebugLoc &DL, Register DestReg, Register SrcReg,
                   bool KillSrc, bool RenamableDest = false,
                   bool RenamableSrc = false) const override;

  void storeRegToStackSlot(
      MachineBasicBlock &MBB, MachineBasicBlock::iterator MBBI, Register SrcReg,
      bool isKill, int FrameIndex, const TargetRegisterClass *RC, Register VReg,
      MachineInstr::MIFlag Flags = MachineInstr::NoFlags) const override;

  void loadRegFromStackSlot(
      MachineBasicBlock &MBB, MachineBasicBlock::iterator MBBI,
      Register DestReg, int FrameIndex, const TargetRegisterClass *RC,
      Register VReg, unsigned SubReg = 0,
      MachineInstr::MIFlag Flags = MachineInstr::NoFlags) const override;

  bool analyzeBranch(MachineBasicBlock &MBB, MachineBasicBlock *&TBB,
                     MachineBasicBlock *&FBB,
                     SmallVectorImpl<MachineOperand> &Cond,
                     bool AllowModify = false) const override;

  unsigned removeBranch(MachineBasicBlock &MBB,
                        int *BytesRemoved = nullptr) const override;

  unsigned insertBranch(MachineBasicBlock &MBB, MachineBasicBlock *TBB,
                        MachineBasicBlock *FBB, ArrayRef<MachineOperand> Cond,
                        const DebugLoc &DL,
                        int *BytesAdded = nullptr) const override;

  bool
  reverseBranchCondition(SmallVectorImpl<MachineOperand> &Cond) const override;

  /// Return true if \p MI is a predicated form (IA64PredForms).
  bool isPredicated(const MachineInstr &MI) const override;

  /// Return true if \p MI has a predicated form, or is a copy between two
  /// virtual general or FP registers (it becomes a predicated mov). An
  /// instruction that writes a physical register is not predicable.
  bool isPredicable(const MachineInstr &MI) const override;

  /// Get the opcode of the predicated form of \p MI, or 0 if it has none.
  /// Set \p OldIdx to the operand index of the old value in that form, or 0
  /// if the form has no old value.
  unsigned getPredicatedOpcode(const MachineInstr &MI, unsigned &OldIdx) const;

  /// Change \p MI into the predicated form \p Opc with the qualifying
  /// predicate \p P. If \p OldIdx is not 0, put the old value \p Old at that
  /// operand index.
  void setPredicatedForm(MachineInstr &MI, unsigned Opc, unsigned OldIdx,
                         Register Old, Register P) const;

  /// Change \p MI into its predicated form with the predicate of the branch
  /// condition \p Pred. A reversed condition uses the complement: the
  /// second target of the compare (getComplementPred). The old value of the result is a new
  /// IMPLICIT_DEF register: insertSelect can replace it. SSA form only.
  bool PredicateInstruction(MachineInstr &MI,
                            ArrayRef<MachineOperand> Pred) const override;

  /// Decide if predication of \p MBB (a triangle) is better than the
  /// branch. The cost is the issue cycles of the block on the path that
  /// did not execute it. The gain is the branch and the expected
  /// misprediction penalty.
  bool isProfitableToIfCvt(MachineBasicBlock &MBB, unsigned NumCycles,
                           unsigned ExtraPredCycles,
                           BranchProbability Probability) const override;

  /// Decide if predication of a diamond (\p TMBB and \p FMBB) is better
  /// than the branch, as for a triangle.
  bool isProfitableToIfCvt(MachineBasicBlock &TMBB, unsigned NumTCycles,
                           unsigned ExtraTCycles, MachineBasicBlock &FMBB,
                           unsigned NumFCycles, unsigned ExtraFCycles,
                           BranchProbability Probability) const override;

  /// A select of two general or FP registers is one predicated mov.
  bool canInsertSelect(const MachineBasicBlock &MBB,
                       ArrayRef<MachineOperand> Cond, Register DstReg,
                       Register TrueReg, Register FalseReg,
                       SelectExpansion &Exp) const override;

  /// Insert a select. If one value comes from a predicated form with the
  /// same predicate and an IMPLICIT_DEF old value, that form writes
  /// \p DstReg and uses the other value as its old value: no mov is
  /// necessary.
  void insertSelect(MachineBasicBlock &MBB, MachineBasicBlock::iterator I,
                    const DebugLoc &DL, Register DstReg,
                    ArrayRef<MachineOperand> Cond, Register TrueReg,
                    Register FalseReg) const override;

  /// Return true if the schedulers must not move instructions across \p MI.
  /// The prologue and epilogue instructions are boundaries, so that their
  /// unwind directives (.save, .fframe, .body, .restore) stay correct.
  bool isSchedulingBoundary(const MachineInstr &MI,
                            const MachineBasicBlock *MBB,
                            const MachineFunction &MF) const override;

  /// Return the pipeliner information of a counted loop (ar.lc and
  /// br.cloop) or of a while loop, or null for any other loop.
  std::unique_ptr<PipelinerLoopInfo>
  analyzeLoopForPipelining(MachineBasicBlock *LoopBB) const override;

  /// Return the pipeliner information of the while loop \p LoopBB that ends
  /// with the branch \p Br back to the loop, or null.
  std::unique_ptr<PipelinerLoopInfo> analyzeWhileLoop(MachineBasicBlock &LoopBB,
                                                      MachineInstr &Br) const;

  /// Return the speculative form (ld.s) of the load \p Opc, or 0.
  static unsigned getSpeculativeLoadOpcode(unsigned Opc);

  /// Return the predicated or-type parallel compare (cmp.eq.or) that has the
  /// same relation as the plain compare \p Opc, or 0. The two predicated
  /// forms have the same operands.
  static unsigned getPredicatedOrCompareOpcode(unsigned Opc);

  /// Find the instructions in \p BB that compute the loop condition \p P:
  /// a plain compare, then up to three parallel compares (cmp.and, cmp.or)
  /// that each read the predicate of the instruction before. Each predicate
  /// but \p P has one use in \p BB, and each instruction has a predicated form.
  /// Put them in \p Chain in program order and return true, or return false.
  bool getLoopConditionChain(const MachineRegisterInfo &MRI, Register P,
                             const MachineBasicBlock &BB,
                             SmallVectorImpl<MachineInstr *> &Chain) const;

  /// Copy the compare \p Cmp to each block after its loop that reads its
  /// predicate, and make those uses read the copy. Add the copies to
  /// \p New.
  void rematerializeConditionUses(MachineInstr &Cmp,
                                  SmallVectorImpl<MachineInstr *> &New) const;

  /// Get the base and offset of the address of the load or store \p MI.
  /// IA-64 has no address offset. In SSA form, an "adds" of the address
  /// register in the same block gives the base and the offset. \p Width is
  /// the access size.
  bool getMemOperandsWithOffsetWidth(
      const MachineInstr &MI, SmallVectorImpl<const MachineOperand *> &BaseOps,
      int64_t &Offset, bool &OffsetIsScalable,
      LocationSize &Width) const override;

  /// Get the increment \p Value of a post-increment load or store, or of
  /// an "adds" with an immediate.
  bool getIncrementValue(const MachineInstr &MI, int &Value) const override;

  /// Return true if \p MI is a post-increment load or store.
  bool isPostIncrement(const MachineInstr &MI) const override;
};

/// The speculative forms of a plain load: the advanced load (ld.a), the
/// speculative advanced load (ld.sa) and the check load (ld.c.clr).
struct IA64SpecLoad {
  unsigned Plain, Advanced, SpecAdvanced, Check;
  bool IsFP;
};

/// Return the speculative forms of the plain load \p Opc, or null.
const IA64SpecLoad *findSpecLoadByPlain(unsigned Opc);
/// Return the speculative forms of the check load \p Opc, or null.
const IA64SpecLoad *findSpecLoadByCheck(unsigned Opc);

} // end namespace llvm

#endif // LLVM_LIB_TARGET_IA64_IA64INSTRINFO_H
