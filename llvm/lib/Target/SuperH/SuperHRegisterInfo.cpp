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
  if (STI.hasSH5())
    return STI.hasFPRegs() ? CSR_SuperH_SH5_FPU_SaveList
                           : CSR_SuperH_SH5_SaveList;
  return STI.hasFPRegs() ? CSR_SuperH_FPU_SaveList : CSR_SuperH_SaveList;
}

/// Return the registers that a call keeps.
const uint32_t *
SuperHRegisterInfo::getCallPreservedMask(const MachineFunction &MF,
                                         CallingConv::ID CC) const {
  const auto &STI = MF.getSubtarget<SuperHSubtarget>();
  if (STI.hasSH5())
    return STI.hasFPRegs() ? CSR_SuperH_SH5_FPU_RegMask
                           : CSR_SuperH_SH5_RegMask;
  return STI.hasFPRegs() ? CSR_SuperH_FPU_RegMask : CSR_SuperH_RegMask;
}

/// Return the registers that an SH-5 call through the SHcompact call
/// trampoline with a 64-bit result keeps. The trampoline changes r10.
const uint32_t *SuperHRegisterInfo::getSH5RetTrampPreservedMask(
    const MachineFunction &MF) const {
  return MF.getSubtarget<SuperHSubtarget>().hasFPRegs()
             ? CSR_SuperH_SH5_FPU_RT_RegMask
             : CSR_SuperH_SH5_RT_RegMask;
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

namespace {
/// The facts about an @(disp,rn) load or store that frame index
/// elimination needs.
struct DispForm {
  /// The largest displacement, or -1 if the instruction has no
  /// displacement operand.
  int MaxDisp = -1;
  /// The access size: the displacement is a multiple of it.
  unsigned Scale = 1;
  /// The SH-2A form with a 12-bit displacement, or 0.
  unsigned Long = 0;
  /// The @rn form, or 0 if there is none (movu.b, movu.w).
  unsigned RegForm = 0;
};
} // namespace

/// Return the displacement facts of \p Opc.
static DispForm getDispForm(unsigned Opc) {
  switch (Opc) {
  case SH::MOVL_LDD:
    return {60, 4, SH::MOVL_LDD12, SH::MOVL_LD};
  case SH::MOVL_STD:
    return {60, 4, SH::MOVL_STD12, SH::MOVL_ST};
  case SH::MOVW_LDD:
    return {30, 2, SH::MOVW_LDD12, SH::MOVW_LD};
  case SH::MOVW_STD:
    return {30, 2, SH::MOVW_STD12, SH::MOVW_ST};
  case SH::MOVB_LDD:
    return {15, 1, SH::MOVB_LDD12, SH::MOVB_LD};
  case SH::MOVB_STD:
    return {15, 1, SH::MOVB_STD12, SH::MOVB_ST};
  case SH::MOVL_LDD12:
    return {4095 * 4, 4, 0, SH::MOVL_LD};
  case SH::MOVL_STD12:
    return {4095 * 4, 4, 0, SH::MOVL_ST};
  case SH::MOVW_LDD12:
    return {4095 * 2, 2, 0, SH::MOVW_LD};
  case SH::MOVW_STD12:
    return {4095 * 2, 2, 0, SH::MOVW_ST};
  case SH::MOVB_LDD12:
    return {4095, 1, 0, SH::MOVB_LD};
  case SH::MOVB_STD12:
    return {4095, 1, 0, SH::MOVB_ST};
  case SH::MOVUW_LDD12:
    return {4095 * 2, 2, 0, 0};
  case SH::MOVUB_LDD12:
    return {4095, 1, 0, 0};
  case SH::FMOVS_LDD12:
    return {4095 * 4, 4, 0, SH::FMOVS_LD};
  case SH::FMOVS_STD12:
    return {4095 * 4, 4, 0, SH::FMOVS_ST};
  default:
    return {};
  }
}

/// Return true if MACH is free from I to UseMI: no instruction in the range
/// reads or writes it, and its value at I is not read later.
static bool isMACHFree(MachineBasicBlock &MBB, MachineBasicBlock::iterator I,
                       MachineBasicBlock::iterator UseMI,
                       const TargetRegisterInfo *TRI) {
  bool InRange = true;
  for (MachineBasicBlock::iterator It = I, E = MBB.end(); It != E; ++It) {
    if (It == UseMI)
      InRange = false;
    if (It->readsRegister(SH::MACH, TRI))
      return false;
    if (It->modifiesRegister(SH::MACH, TRI)) {
      // A write in the range destroys the saved value. A write after the
      // range ends the old value of MACH.
      if (InRange)
        return false;
      return true;
    }
  }
  return llvm::none_of(MBB.successors(), [](const MachineBasicBlock *S) {
    return S->isLiveIn(SH::MACH);
  });
}

/// Save Reg in MACH (lds) before I and restore it (sts) before UseMI.
bool SuperHRegisterInfo::saveScavengerRegister(
    MachineBasicBlock &MBB, MachineBasicBlock::iterator I,
    MachineBasicBlock::iterator &UseMI, const TargetRegisterClass *RC,
    Register Reg) const {
  if (!SH::GPRRegClass.contains(Reg) || !isMACHFree(MBB, I, UseMI, this))
    return false;
  const TargetInstrInfo &TII = *MBB.getParent()->getSubtarget().getInstrInfo();
  DebugLoc DL = I != MBB.end() ? I->getDebugLoc() : DebugLoc();
  BuildMI(MBB, I, DL, TII.get(SH::MACH_LD)).addReg(Reg);
  BuildMI(MBB, UseMI, DL, TII.get(SH::MACH_ST), Reg);
  return true;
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

  DispForm Form = getDispForm(Opc);
  if (Form.MaxDisp >= 0) {
    MachineOperand &DispMO = MI.getOperand(FIOperandNum + 1);
    Offset += DispMO.getImm();
    auto Fits = [&](int64_t Max) {
      return Offset >= 0 && Offset <= Max && Offset % Form.Scale == 0;
    };
    // On the SH-2A, a 16-bit form whose displacement is too large becomes
    // the 32-bit form with a 12-bit displacement. The operands are the
    // same.
    if (!Fits(Form.MaxDisp) && Form.Long && STI.hasSH2A() &&
        Fits(int64_t(Form.MaxDisp / 15) * 4095)) {
      MI.setDesc(TII.get(Form.Long));
      Form.MaxDisp = Form.MaxDisp / 15 * 4095;
    }
    if (Fits(Form.MaxDisp)) {
      MI.getOperand(FIOperandNum).ChangeToRegister(FrameReg, false);
      DispMO.setImm(Offset);
      return false;
    }
    Register Tmp = MakeAddress(Offset);
    MI.getOperand(FIOperandNum).ChangeToRegister(Tmp, false, false, true);
    if (Form.RegForm) {
      MI.removeOperand(FIOperandNum + 1);
      MI.setDesc(TII.get(Form.RegForm));
    } else {
      DispMO.setImm(0);
    }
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
