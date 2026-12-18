//===-- AlphaRegisterInfo.cpp - Alpha register information ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "AlphaRegisterInfo.h"
#include "AlphaFrameLowering.h"
#include "AlphaInstrInfo.h"
#include "AlphaSubtarget.h"
#include "llvm/ADT/BitVector.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;

#define GET_REGINFO_TARGET_DESC
#include "AlphaGenRegisterInfo.inc"

/// Make the register information. R26 holds the return address.
AlphaRegisterInfo::AlphaRegisterInfo() : AlphaGenRegisterInfo(Alpha::R26) {}

/// Return the registers that a function must keep: ra, s0 to s5, fp and f2
/// to f9.
const MCPhysReg *
AlphaRegisterInfo::getCalleeSavedRegs(const MachineFunction *MF) const {
  return CSR_Alpha_SaveList;
}

/// Return the registers that a call keeps.
const uint32_t *
AlphaRegisterInfo::getCallPreservedMask(const MachineFunction &MF,
                                        CallingConv::ID CC) const {
  return CSR_Alpha_RegMask;
}

/// Return the registers that the register allocator must not use: at, gp,
/// sp, zero, f31, and fp when the function has a frame pointer.
BitVector AlphaRegisterInfo::getReservedRegs(const MachineFunction &MF) const {
  BitVector Reserved(getNumRegs());
  for (MCPhysReg Reg :
       {Alpha::R28, Alpha::R29, Alpha::R30, Alpha::R31, Alpha::F31})
    Reserved.set(Reg);
  if (MF.getSubtarget().getFrameLowering()->hasFP(MF))
    Reserved.set(Alpha::R15);
  return Reserved;
}

/// Return the register that the frame offsets are relative to: fp if the
/// function has a frame pointer, else sp.
Register AlphaRegisterInfo::getFrameRegister(const MachineFunction &MF) const {
  return MF.getSubtarget().getFrameLowering()->hasFP(MF) ? Alpha::R15
                                                         : Alpha::R30;
}

/// Return true if \p FI is the save slot of a callee-saved register.
static bool isCalleeSavedSlot(const MachineFrameInfo &MFI, int FI) {
  for (const CalleeSavedInfo &CSI : MFI.getCalleeSavedInfo())
    if (CSI.getFrameIdx() == FI)
      return true;
  return false;
}

/// Replace a frame index operand with the frame register and an offset.
///
/// Each instruction with a frame index has the form "disp(FI)": the operand
/// before the frame index is the displacement. The save slots of the
/// callee-saved registers are always relative to sp, because the prologue
/// saves them before it sets fp and the epilogue restores them after it
/// sets sp from fp. If the offset does not fit in 16 bits, LDAH adds the
/// high part in R28.
bool AlphaRegisterInfo::eliminateFrameIndex(MachineBasicBlock::iterator II,
                                            int SPAdj, unsigned FIOperandNum,
                                            RegScavenger *RS) const {
  MachineInstr &MI = *II;
  MachineFunction &MF = *MI.getParent()->getParent();
  const MachineFrameInfo &MFI = MF.getFrameInfo();
  int FI = MI.getOperand(FIOperandNum).getIndex();

  bool CSRSlot = isCalleeSavedSlot(MFI, FI);
  Register Base = CSRSlot ? Register(Alpha::R30) : getFrameRegister(MF);
  int64_t Offset = MFI.getObjectOffset(FI) + MFI.getStackSize() + SPAdj +
                   MI.getOperand(FIOperandNum - 1).getImm();
  // In a split frame, the prologue saves and the epilogue restores the
  // callee-saved registers while sp is at the bottom of the save area.
  if (CSRSlot && AlphaFrameLowering::isSplitFrame(MF) &&
      (MI.getFlag(MachineInstr::FrameSetup) ||
       MI.getFlag(MachineInstr::FrameDestroy)))
    Offset -= MFI.getStackSize() - AlphaFrameLowering::getCalleeSavedAreaSize(MF);

  if (!isInt<16>(Offset)) {
    assert(isInt<32>(Offset) && "frame is too large");
    int64_t Lo = SignExtend64<16>(Offset);
    int64_t Hi = (Offset - Lo) >> 16;
    const TargetInstrInfo &TII = *MF.getSubtarget().getInstrInfo();
    BuildMI(*MI.getParent(), II, MI.getDebugLoc(), TII.get(Alpha::LDAH),
            Alpha::R28)
        .addImm(Hi)
        .addReg(Base);
    Base = Alpha::R28;
    Offset = Lo;
  }
  MI.getOperand(FIOperandNum).ChangeToRegister(Base, false);
  MI.getOperand(FIOperandNum - 1).ChangeToImmediate(Offset);
  return false;
}
