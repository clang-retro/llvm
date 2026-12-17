//===-- SuperHRegisterInfo.cpp - SuperH register information --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SuperH register information and the frame index
// elimination.
//
//===----------------------------------------------------------------------===//

#include "SuperHRegisterInfo.h"
#include "SuperHFrameLowering.h"
#include "SuperHInstrInfo.h"
#include "SuperHSubtarget.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/IR/Function.h"

using namespace llvm;

#define GET_REGINFO_TARGET_DESC
#include "SuperHGenRegisterInfo.inc"

/// Make the register information. PR holds the return address.
SuperHRegisterInfo::SuperHRegisterInfo() : SuperHGenRegisterInfo(SH::PR) {}

/// Return true if the function is an interrupt handler.
static bool isInterruptHandler(const MachineFunction &MF) {
  return MF.getFunction().hasFnAttribute("interrupt");
}

/// Return the callee-saved registers. An interrupt handler saves all the
/// registers that it changes.
const MCPhysReg *
SuperHRegisterInfo::getCalleeSavedRegs(const MachineFunction *MF) const {
  const auto &STI = MF->getSubtarget<SuperHSubtarget>();
  if (isInterruptHandler(*MF))
    return STI.hasFPRegs() ? CSR_SuperH_Interrupt_FPU_SaveList
                           : CSR_SuperH_Interrupt_SaveList;
  return STI.hasFPRegs() ? CSR_SuperH_FPU_SaveList : CSR_SuperH_SaveList;
}

/// Return the registers that a call keeps.
const uint32_t *
SuperHRegisterInfo::getCallPreservedMask(const MachineFunction &MF,
                                         CallingConv::ID CC) const {
  const auto &STI = MF.getSubtarget<SuperHSubtarget>();
  return STI.hasFPRegs() ? CSR_SuperH_FPU_RegMask : CSR_SuperH_RegMask;
}

/// Return the reserved registers: the stack pointer, the frame pointer when
/// the function has one, and the control registers.
BitVector SuperHRegisterInfo::getReservedRegs(const MachineFunction &MF) const {
  BitVector Reserved(getNumRegs());
  const SuperHFrameLowering *TFI = getFrameLowering(MF);

  auto ReserveWithAliases = [&](MCRegister R) {
    for (MCRegAliasIterator AI(R, this, true); AI.isValid(); ++AI)
      Reserved.set(*AI);
  };

  Reserved.set(SH::R15);
  if (TFI->hasFP(MF))
    Reserved.set(SH::R14);
  for (MCRegister R : {SH::SR, SH::GBR, SH::VBR, SH::SSR, SH::SPC, SH::SGR,
                       SH::DBR, SH::PC, SH::FPSCR})
    ReserveWithAliases(R);
  // The banked registers and the second floating-point bank are not
  // allocatable.
  for (unsigned I = 0; I != 8; ++I)
    Reserved.set(SH::R0_BANK + I);
  ReserveWithAliases(SH::XMTRX);
  return Reserved;
}

/// Return r14 if the function has a frame pointer, else r15.
Register SuperHRegisterInfo::getFrameRegister(const MachineFunction &MF) const {
  return getFrameLowering(MF)->hasFP(MF) ? SH::R14 : SH::R15;
}

/// Return the largest displacement of an @(disp,rn) form, or -1 if the
/// instruction has no displacement operand.
static int getMaxDisp(unsigned Opc) {
  switch (Opc) {
  case SH::MOVL_LDD:
  case SH::MOVL_STD:
    return 60;
  case SH::MOVW_LDD:
  case SH::MOVW_STD:
    return 30;
  case SH::MOVB_LDD:
  case SH::MOVB_STD:
    return 15;
  default:
    return -1;
  }
}

/// Return the @rn form of an @(disp,rn) load or store.
static unsigned getRegisterForm(unsigned Opc) {
  switch (Opc) {
  case SH::MOVL_LDD:
    return SH::MOVL_LD;
  case SH::MOVL_STD:
    return SH::MOVL_ST;
  case SH::MOVW_LDD:
    return SH::MOVW_LD;
  case SH::MOVW_STD:
    return SH::MOVW_ST;
  case SH::MOVB_LDD:
    return SH::MOVB_LD;
  case SH::MOVB_STD:
    return SH::MOVB_ST;
  default:
    llvm_unreachable("not a displacement form");
  }
}

/// Replace the frame index operand with the frame register and an offset.
/// If the offset does not fit the instruction, compute the address in a new
/// virtual register. The frame index scavenger gives it a physical register
/// later.
bool SuperHRegisterInfo::eliminateFrameIndex(MachineBasicBlock::iterator II,
                                             int SPAdj, unsigned FIOperandNum,
                                             RegScavenger *RS) const {
  MachineInstr &MI = *II;
  MachineBasicBlock &MBB = *MI.getParent();
  MachineFunction &MF = *MBB.getParent();
  const auto &STI = MF.getSubtarget<SuperHSubtarget>();
  const SuperHInstrInfo &TII = *STI.getInstrInfo();
  const SuperHFrameLowering *TFI = getFrameLowering(MF);
  MachineRegisterInfo &MRI = MF.getRegInfo();
  DebugLoc DL = MI.getDebugLoc();

  int FI = MI.getOperand(FIOperandNum).getIndex();
  Register FrameReg;
  int64_t Offset =
      TFI->getFrameIndexReference(MF, FI, FrameReg).getFixed() + SPAdj;
  unsigned Opc = MI.getOpcode();

  // Debug values take the register and the offset as they are.
  if (MI.isDebugValue()) {
    MI.getOperand(FIOperandNum).ChangeToRegister(FrameReg, false);
    MI.getDebugOffset().ChangeToImmediate(Offset);
    return false;
  }

  // Make a register that holds the frame register plus Off, before II.
  auto MakeAddress = [&](int64_t Off) -> Register {
    Register Tmp = MRI.createVirtualRegister(&SH::GPRRegClass);
    TII.addFrameOffset(MBB, II, DL, Tmp, FrameReg, Off);
    return Tmp;
  };

  int MaxDisp = getMaxDisp(Opc);
  if (MaxDisp >= 0) {
    MachineOperand &DispMO = MI.getOperand(FIOperandNum + 1);
    Offset += DispMO.getImm();
    unsigned Scale = MaxDisp == 60 ? 4 : MaxDisp == 30 ? 2 : 1;
    if (Offset >= 0 && Offset <= MaxDisp && Offset % Scale == 0) {
      MI.getOperand(FIOperandNum).ChangeToRegister(FrameReg, false);
      DispMO.setImm(Offset);
      return false;
    }
    Register Tmp = MakeAddress(Offset);
    MI.getOperand(FIOperandNum).ChangeToRegister(Tmp, false, false, true);
    MI.removeOperand(FIOperandNum + 1);
    MI.setDesc(TII.get(getRegisterForm(Opc)));
    return false;
  }

  switch (Opc) {
  case SH::FMOVS_LD:
  case SH::FMOVS_ST:
  case SH::MOVL_LD:
  case SH::MOVL_ST:
  case SH::MOVW_LD:
  case SH::MOVW_ST:
  case SH::MOVB_LD:
  case SH::MOVB_ST:
  case SH::FLOAD_D:
  case SH::FSTORE_D:
  case SH::FPUL_LOAD:
  case SH::FPUL_STORE: {
    // @rn forms: no displacement.
    if (Offset == 0) {
      MI.getOperand(FIOperandNum).ChangeToRegister(FrameReg, false);
      return false;
    }
    Register Tmp = MakeAddress(Offset);
    MI.getOperand(FIOperandNum).ChangeToRegister(Tmp, false, false, true);
    return false;
  }
  case SH::FRAMEADDR: {
    // dst = frame register + offset.
    Offset += MI.getOperand(FIOperandNum + 1).getImm();
    TII.addFrameOffset(MBB, II, DL, MI.getOperand(0).getReg(), FrameReg,
                       Offset);
    MI.eraseFromParent();
    return true;
  }
  default:
    llvm_unreachable("unexpected frame index operand");
  }
}
