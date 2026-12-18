//===-- WinFunctionTable.h - Windows NT RISC function table ----*- C++ -*--===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file writes the .pdata function table of Windows NT on MIPS, Alpha
// and PowerPC. Windows NT 3.1 to 4.0 on MIPS, Alpha and PowerPC use the same
// entry: five 32-bit words (IMAGE_ALPHA_RUNTIME_FUNCTION_ENTRY, also
// RUNTIME_FUNCTION in the MIPS and PowerPC parts of winnt.h):
//
//   BeginAddress      address of the first instruction of the function
//   EndAddress        address after the last instruction of the function
//   ExceptionHandler  address of the language handler, or 0
//   HandlerData       data for the handler, or 0
//   PrologEndAddress  address after the last instruction of the prologue
//
// The addresses are virtual addresses, not RVAs, so each one has a 32-bit
// absolute relocation. The system unwinder reads the prologue instructions
// from BeginAddress to PrologEndAddress to undo them.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_CODEGEN_ASMPRINTER_WINFUNCTIONTABLE_H
#define LLVM_LIB_CODEGEN_ASMPRINTER_WINFUNCTIONTABLE_H

#include "llvm/CodeGen/AsmPrinterHandler.h"
#include "llvm/Support/Compiler.h"

namespace llvm {

class MCSection;
class MCSymbol;
class Triple;

class LLVM_LIBRARY_VISIBILITY WinFunctionTable : public AsmPrinterHandler {
  /// The printer that writes the function and its table entry.
  AsmPrinter *Asm;
  /// The label after the last instruction of the prologue, or null before
  /// the first instruction that is not part of the prologue.
  MCSymbol *PrologEnd = nullptr;
  /// The label after the last instruction of the function.
  MCSymbol *FunctionEnd = nullptr;
  /// The section of the function's code.
  MCSection *TextSection = nullptr;
  /// True while the printer writes the instructions of the entry block.
  bool InEntryBlock = false;

public:
  /// Makes a handler that writes to the streamer of \p A.
  WinFunctionTable(AsmPrinter *A);
  ~WinFunctionTable() override;

  /// Returns true if the programs of \p TT need this function table.
  static bool isNeeded(const Triple &TT);

  /// Does nothing: each function writes its own entry.
  void endModule() override {}

  /// Clears the labels of the last function.
  void beginFunction(const MachineFunction *MF) override;

  /// Puts the prologue end label before the first instruction of the entry
  /// block that is not part of the prologue.
  void beginInstruction(const MachineInstr *MI) override;

  /// Puts the end label after the last instruction of the function.
  void markFunctionEnd() override;

  /// Writes the function table entry of \p MF in the .pdata section.
  void endFunction(const MachineFunction *MF) override;
};

} // namespace llvm

#endif
