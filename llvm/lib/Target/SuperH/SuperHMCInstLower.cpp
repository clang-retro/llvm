//===-- SuperHMCInstLower.cpp - Lower MachineInstr to MCInst --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SuperHMCInstLower.h"
#include "MCTargetDesc/SuperHBaseInfo.h"
#include "MCTargetDesc/SuperHMCAsmInfo.h"
#include "MCTargetDesc/SuperHMCTargetDesc.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineBasicBlock.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"

using namespace llvm;

/// Lower one operand.
bool SuperHMCInstLower::lowerOperand(const MachineOperand &MO,
                                     MCOperand &MCOp) const {
  const MCSymbol *Sym = nullptr;
  switch (MO.getType()) {
  case MachineOperand::MO_Register:
    if (MO.isImplicit())
      return false;
    MCOp = MCOperand::createReg(MO.getReg());
    return true;
  case MachineOperand::MO_Immediate:
    MCOp = MCOperand::createImm(MO.getImm());
    return true;
  case MachineOperand::MO_RegisterMask:
    return false;
  case MachineOperand::MO_MachineBasicBlock:
    Sym = MO.getMBB()->getSymbol();
    break;
  case MachineOperand::MO_GlobalAddress:
    Sym = Printer.getSymbol(MO.getGlobal());
    break;
  case MachineOperand::MO_ExternalSymbol:
    Sym = Printer.GetExternalSymbolSymbol(MO.getSymbolName());
    break;
  case MachineOperand::MO_BlockAddress:
    Sym = Printer.GetBlockAddressSymbol(MO.getBlockAddress());
    break;
  case MachineOperand::MO_JumpTableIndex:
    Sym = Printer.GetJTISymbol(MO.getIndex());
    break;
  case MachineOperand::MO_ConstantPoolIndex:
    // After the constant island pass, the index is the label of the entry
    // in the code.
    Sym = Printer.GetCPISymbol(MO.getIndex());
    break;
  default:
    llvm_unreachable("unexpected operand type");
  }
  const MCExpr *Expr = MCSymbolRefExpr::create(Sym, Ctx);
  if (!MO.isJTI() && !MO.isMBB() && MO.getOffset() != 0)
    Expr = MCBinaryExpr::createAdd(
        Expr, MCConstantExpr::create(MO.getOffset(), Ctx), Ctx);
  // The 16-bit parts of an SHmedia address (movi and shori).
  switch (MO.getTargetFlags()) {
  case SHII::MO_SM_LOW16:
    Expr = MCSpecifierExpr::create(Expr, SH::S_IMM_LOW16, Ctx);
    break;
  case SHII::MO_SM_MEDLOW16:
    Expr = MCSpecifierExpr::create(Expr, SH::S_IMM_MEDLOW16, Ctx);
    break;
  default:
    break;
  }
  MCOp = MCOperand::createExpr(Expr);
  return true;
}

/// Lower MI to OutMI.
void SuperHMCInstLower::lower(const MachineInstr &MI, MCInst &OutMI) const {
  // JMP_JT is a jmp with an extra jump table operand for the code
  // generator only.
  if (MI.getOpcode() == SH::JMP_JT) {
    OutMI.setOpcode(SH::JMP);
    OutMI.addOperand(MCOperand::createReg(MI.getOperand(0).getReg()));
    return;
  }
  OutMI.setOpcode(MI.getOpcode());
  for (const MachineOperand &MO : MI.operands()) {
    MCOperand MCOp;
    if (lowerOperand(MO, MCOp))
      OutMI.addOperand(MCOp);
  }
}
