//===-- AlphaInstrInfo.h - Alpha instruction information --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the Alpha instruction information of the code generator.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_ALPHA_ALPHAINSTRINFO_H
#define LLVM_LIB_TARGET_ALPHA_ALPHAINSTRINFO_H

#include "AlphaRegisterInfo.h"
#include "llvm/CodeGen/TargetInstrInfo.h"

#define GET_INSTRINFO_HEADER
#include "AlphaGenInstrInfo.inc"

namespace llvm {

class AlphaSubtarget;

/// The Alpha instruction information: copies, spills and branches.
class AlphaInstrInfo : public AlphaGenInstrInfo {
  const AlphaRegisterInfo RI;

public:
  /// Make the instruction information.
  explicit AlphaInstrInfo(const AlphaSubtarget &STI);

  /// Return the register information.
  const AlphaRegisterInfo &getRegisterInfo() const { return RI; }

  /// Return true if the scheduler must not move instructions across MI.
  /// The instructions of the prologue and the epilogue stay in place, so
  /// that the Windows NT unwinder reads the prologue as the .pdata entry
  /// gives it.
  bool isSchedulingBoundary(const MachineInstr &MI,
                            const MachineBasicBlock *MBB,
                            const MachineFunction &MF) const override;

  /// Copy SrcReg to DestReg: BIS for integer registers, CPYS for
  /// floating-point registers.
  void copyPhysReg(MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
                   const DebugLoc &DL, Register DestReg, Register SrcReg,
                   bool KillSrc, bool RenamableDest = false,
                   bool RenamableSrc = false) const override;

  /// Store a register to a stack slot with STQ or STT.
  void storeRegToStackSlot(
      MachineBasicBlock &MBB, MachineBasicBlock::iterator MI, Register SrcReg,
      bool IsKill, int FrameIndex, const TargetRegisterClass *RC, Register VReg,
      MachineInstr::MIFlag Flags = MachineInstr::NoFlags) const override;

  /// Load a register from a stack slot with LDQ or LDT.
  void loadRegFromStackSlot(
      MachineBasicBlock &MBB, MachineBasicBlock::iterator MI, Register DestReg,
      int FrameIndex, const TargetRegisterClass *RC, Register VReg,
      unsigned SubReg = 0,
      MachineInstr::MIFlag Flags = MachineInstr::NoFlags) const override;

  /// Return the register that MI loads from a stack slot, or no register.
  Register isLoadFromStackSlot(const MachineInstr &MI,
                               int &FrameIndex) const override;

  /// Return the register that MI stores to a stack slot, or no register.
  Register isStoreToStackSlot(const MachineInstr &MI,
                              int &FrameIndex) const override;

  /// Find the branches at the end of MBB. Cond gets the opcode of the
  /// conditional branch and its register.
  bool analyzeBranch(MachineBasicBlock &MBB, MachineBasicBlock *&TBB,
                     MachineBasicBlock *&FBB,
                     SmallVectorImpl<MachineOperand> &Cond,
                     bool AllowModify = false) const override;

  /// Remove the branches at the end of MBB.
  unsigned removeBranch(MachineBasicBlock &MBB,
                        int *BytesRemoved = nullptr) const override;

  /// Add the branches to TBB and FBB at the end of MBB.
  unsigned insertBranch(MachineBasicBlock &MBB, MachineBasicBlock *TBB,
                        MachineBasicBlock *FBB, ArrayRef<MachineOperand> Cond,
                        const DebugLoc &DL,
                        int *BytesAdded = nullptr) const override;

  /// Invert the condition of a branch.
  bool
  reverseBranchCondition(SmallVectorImpl<MachineOperand> &Cond) const override;

  /// Return the branch target of a branch instruction.
  MachineBasicBlock *getBranchDestBlock(const MachineInstr &MI) const override;

  /// Expand the pseudo-instructions that remain after register allocation.
  bool expandPostRAPseudo(MachineInstr &MI) const override;

  /// Return the size of MI in bytes.
  unsigned getInstSizeInBytes(const MachineInstr &MI) const override;

  /// Add Amount to SrcReg and put the result in DestReg. Use LDA for a
  /// 16-bit amount, LDAH and LDA for a 32-bit amount.
  void addImmediate(MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
                    const DebugLoc &DL, Register DestReg, Register SrcReg,
                    int64_t Amount,
                    MachineInstr::MIFlag Flag = MachineInstr::NoFlags) const;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_ALPHA_ALPHAINSTRINFO_H
