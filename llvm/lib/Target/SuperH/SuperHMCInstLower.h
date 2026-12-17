//===-- SuperHMCInstLower.h - Lower MachineInstr to MCInst ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_SUPERHMCINSTLOWER_H
#define LLVM_LIB_TARGET_SUPERH_SUPERHMCINSTLOWER_H

namespace llvm {

class AsmPrinter;
class MCContext;
class MCInst;
class MCOperand;
class MachineInstr;
class MachineOperand;

/// Lower a MachineInstr to an MCInst.
class SuperHMCInstLower {
  MCContext &Ctx;
  AsmPrinter &Printer;

public:
  SuperHMCInstLower(MCContext &Ctx, AsmPrinter &Printer)
      : Ctx(Ctx), Printer(Printer) {}

  /// Lower MI to OutMI.
  void lower(const MachineInstr &MI, MCInst &OutMI) const;

  /// Lower one operand. Return false if the operand has no MC form (an
  /// implicit register or a register mask).
  bool lowerOperand(const MachineOperand &MO, MCOperand &MCOp) const;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_SUPERHMCINSTLOWER_H
