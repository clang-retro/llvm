//===-- SuperHInstrInfo.h - SuperH instruction information ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SuperH instruction information.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_SUPERHINSTRINFO_H
#define LLVM_LIB_TARGET_SUPERH_SUPERHINSTRINFO_H

#include "SuperHRegisterInfo.h"
#include "llvm/CodeGen/TargetInstrInfo.h"

#define GET_INSTRINFO_HEADER
#include "SuperHGenInstrInfo.inc"

namespace llvm {

class SuperHSubtarget;

class SuperHInstrInfo : public SuperHGenInstrInfo {
  const SuperHRegisterInfo RI;
  const SuperHSubtarget &STI;

public:
  /// Make the instruction information.
  explicit SuperHInstrInfo(const SuperHSubtarget &STI);

  const SuperHRegisterInfo &getRegisterInfo() const { return RI; }

  /// Copy a physical register to another one.
  void copyPhysReg(MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
                   const DebugLoc &DL, Register DestReg, Register SrcReg,
                   bool KillSrc, bool RenamableDest = false,
                   bool RenamableSrc = false) const override;

  /// Store a register to a stack slot.
  void storeRegToStackSlot(
      MachineBasicBlock &MBB, MachineBasicBlock::iterator MI, Register SrcReg,
      bool IsKill, int FrameIndex, const TargetRegisterClass *RC, Register VReg,
      MachineInstr::MIFlag Flags = MachineInstr::NoFlags) const override;

  /// Load a register from a stack slot.
  void loadRegFromStackSlot(
      MachineBasicBlock &MBB, MachineBasicBlock::iterator MI, Register DestReg,
      int FrameIndex, const TargetRegisterClass *RC, Register VReg,
      unsigned SubReg = 0,
      MachineInstr::MIFlag Flags = MachineInstr::NoFlags) const override;

  /// Return the register that MI loads from stack slot FrameIndex, or 0.
  Register isLoadFromStackSlot(const MachineInstr &MI,
                               int &FrameIndex) const override;

  /// Return the register that MI stores to stack slot FrameIndex, or 0.
  Register isStoreToStackSlot(const MachineInstr &MI,
                              int &FrameIndex) const override;

  /// Read the branches at the end of a block. Cond is the opcode of the
  /// conditional branch (BT or BF). For an SHmedia branch (SM_BCC or
  /// SM_BCCI), Cond is the opcode, the condition and the two compare
  /// operands.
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

  /// Swap BT and BF, or give the opposite SHmedia condition.
  bool
  reverseBranchCondition(SmallVectorImpl<MachineOperand> &Cond) const override;

  /// Return the size of an instruction in bytes. A branch with a delay
  /// slot that is not filled yet counts the nop of the slot.
  unsigned getInstSizeInBytes(const MachineInstr &MI) const override;

  /// Return the size of one instruction in bytes, without the other
  /// instructions of its bundle.
  unsigned getSingleInstSize(const MachineInstr &MI) const;

  /// Expand the pseudo instructions after register allocation.
  bool expandPostRAPseudo(MachineInstr &MI) const override;

  /// cmp/eq #imm,r0 is a compare: give its register and immediate.
  bool analyzeCompare(const MachineInstr &MI, Register &SrcReg,
                      Register &SrcReg2, int64_t &Mask,
                      int64_t &Value) const override;

  /// Remove "cmp/eq #1,r0" when r0 is a copy of "movt": T is already the
  /// result. This occurs after cas.l in the J2 atomic loops.
  bool optimizeCompareInstr(MachineInstr &CmpInstr, Register SrcReg,
                            Register SrcReg2, int64_t Mask, int64_t Value,
                            const MachineRegisterInfo *MRI) const override;

  /// Put the constant Imm in Reg: mov #imm, two instructions, or a load
  /// from the constant pool.
  void loadImmediate(MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
                     const DebugLoc &DL, Register Reg, int64_t Imm,
                     MachineInstr::MIFlag Flag = MachineInstr::NoFlags) const;

  /// Put the address of the external symbol Sym in Reg: a load from the
  /// constant pool.
  void
  loadSymbolAddress(MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
                    const DebugLoc &DL, Register Reg, StringRef Sym,
                    MachineInstr::MIFlag Flag = MachineInstr::NoFlags) const;

  /// Set Dst to Base + Offset. Dst and Base must be different registers.
  void addFrameOffset(MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
                      const DebugLoc &DL, Register Dst, Register Base,
                      int64_t Offset) const;

  /// Push Reg on the stack (mov.l rn,@-r15 and the related forms).
  void pushRegister(MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
                    const DebugLoc &DL, MCRegister Reg) const;

  /// Pop Reg from the stack (mov.l @r15+,rn and the related forms).
  void popRegister(MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
                   const DebugLoc &DL, MCRegister Reg) const;

  /// Put the constant Imm in Reg with SHmedia movi and shori (one to four
  /// instructions).
  void loadSMImmediate(MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
                       const DebugLoc &DL, Register Reg, int64_t Imm,
                       MachineInstr::MIFlag Flag = MachineInstr::NoFlags) const;

  /// Set Dst to Base + Offset with SHmedia instructions (addi.l, or a
  /// constant and add.l). Dst and Base must be different registers.
  void addSMFrameOffset(MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
                        const DebugLoc &DL, Register Dst, Register Base,
                        int64_t Offset) const;

  /// Return the SHmedia register class of the physical register Reg.
  static const TargetRegisterClass *getSMRegClass(MCRegister Reg);

  /// Return the opcode of the SHmedia branch with condition CC that
  /// branches through a target register (beq, bnei, ...).
  static unsigned getSMBranchOpcode(int64_t CC, bool Imm);

private:
  /// Return the SHmedia store and load opcodes that spill a register of RC.
  static std::pair<unsigned, unsigned>
  getSMSpillOpcodes(const TargetRegisterClass *RC);

  /// Copy an SHmedia register (general or floating-point). Return false if
  /// no SHmedia instruction copies the pair.
  bool copySMRegister(MachineBasicBlock &MBB, MachineBasicBlock::iterator MI,
                      const DebugLoc &DL, Register DestReg, Register SrcReg,
                      bool KillSrc) const;

  /// Expand MOVi32 into the shortest sequence.
  void expandMOVi32(MachineInstr &MI) const;
  /// Expand FLOAD_D, FSTORE_D, FPUL_LOAD and FPUL_STORE.
  void expandMemPseudo(MachineInstr &MI) const;
  /// Expand FPSCR_TOGGLE_PR.
  void expandTogglePR(MachineInstr &MI) const;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_SUPERHINSTRINFO_H
