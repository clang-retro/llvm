//===-- WinFunctionTable.cpp - Windows NT RISC function table -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file writes the .pdata function table of Windows NT on MIPS. See
// WinFunctionTable.h for the format of an entry.
//
//===----------------------------------------------------------------------===//

#include "WinFunctionTable.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/TargetParser/Triple.h"

using namespace llvm;

// Makes a handler that writes to the streamer of A.
WinFunctionTable::WinFunctionTable(AsmPrinter *A) : Asm(A) {}

// Destroys the handler.
WinFunctionTable::~WinFunctionTable() = default;

// Returns true for the Windows NT targets that use the five-word function
// table entry: MIPS, Alpha and PowerPC. Windows CE uses a different (two-word)
// entry, and it does not need a table to run C programs.
bool WinFunctionTable::isNeeded(const Triple &TT) {
  return TT.isOSWindowsNT() && TT.isOSBinFormatCOFF() &&
         (TT.getArch() == Triple::mipsel || TT.getArch() == Triple::ppcle ||
          TT.getArch() == Triple::alpha);
}

// Clears the labels of the last function.
void WinFunctionTable::beginFunction(const MachineFunction *MF) {
  PrologEnd = nullptr;
  FunctionEnd = nullptr;
  InEntryBlock = true;
}

// Puts the prologue end label before the first instruction of the entry
// block that is not part of the prologue (FrameSetup). If the entry block
// has only prologue instructions, the label goes before the first
// instruction of the next block.
void WinFunctionTable::beginInstruction(const MachineInstr *MI) {
  if (PrologEnd || !InEntryBlock)
    return;
  if (MI->getParent() != &MI->getMF()->front()) {
    // The entry block has only prologue instructions.
    InEntryBlock = false;
    PrologEnd = Asm->createTempSymbol("prolog_end");
    Asm->OutStreamer->emitLabel(PrologEnd);
    return;
  }
  if (MI->getFlag(MachineInstr::FrameSetup) || MI->isMetaInstruction() ||
      MI->isCFIInstruction() || MI->isPosition())
    return;
  PrologEnd = Asm->createTempSymbol("prolog_end");
  Asm->OutStreamer->emitLabel(PrologEnd);
}

// Puts the end label after the last instruction of the function, and
// records the code section for endFunction().
void WinFunctionTable::markFunctionEnd() {
  TextSection = Asm->OutStreamer->getCurrentSectionOnly();
  FunctionEnd = Asm->createTempSymbol("func_table_end");
  Asm->OutStreamer->emitLabel(FunctionEnd);
  // A function that is all prologue ends its prologue at its end.
  if (!PrologEnd)
    PrologEnd = FunctionEnd;
}

// Writes the function table entry of MF in the .pdata section that goes with
// the code section (an associative COMDAT section for COMDAT code).
void WinFunctionTable::endFunction(const MachineFunction *MF) {
  if (!FunctionEnd || MF->empty())
    return;
  MCStreamer &OS = *Asm->OutStreamer;
  MCContext &Ctx = OS.getContext();
  MCSymbol *Begin = Asm->CurrentFnSym;

  OS.pushSection();
  OS.switchSection(OS.getAssociatedPDataSection(TextSection));
  OS.emitValueToAlignment(Align(4));
  OS.emitValue(MCSymbolRefExpr::create(Begin, Ctx), 4);
  OS.emitValue(MCSymbolRefExpr::create(FunctionEnd, Ctx), 4);
  OS.emitIntValue(0, 4); // ExceptionHandler
  OS.emitIntValue(0, 4); // HandlerData
  OS.emitValue(MCSymbolRefExpr::create(PrologEnd, Ctx), 4);
  OS.popSection();
}
