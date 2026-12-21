//===-- CodeGen/AsmPrinter/IA64Exception.cpp - IA-64 EH tables ------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file writes the exception tables of IA-64. The unwind information
// block of a procedure has a header, the unwind descriptors, the linkage
// table offset of the personality routine and then the language-specific
// data area (LSDA). The assembler writes the first three parts; the LSDA
// comes after the ".handlerdata" directive, before ".endp":
//
//      .personality  __gxx_personality_v0#
//      .handlerdata
//      <the LSDA>
//      .endp         f#
//
// The LSDA has the format of the DWARF exception tables (EHStreamer).
//
//===----------------------------------------------------------------------===//

#include "DwarfException.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/IR/EHPersonalities.h"
#include "llvm/IR/Function.h"
#include "llvm/MC/MCStreamer.h"

using namespace llvm;

IA64Exception::IA64Exception(AsmPrinter *A) : EHStreamer(A) {}

IA64Exception::~IA64Exception() = default;

/// Write the personality routine and the LSDA of \p MF after its unwind
/// descriptors, and then end its unwind information.
void IA64Exception::endFunction(const MachineFunction *MF) {
  MCTargetStreamer *TS = Asm->OutStreamer->getTargetStreamer();
  if (!TS)
    return;

  // Without a personality routine, IA64AsmPrinter ended the procedure after
  // its code.
  const Function &F = MF->getFunction();
  if (!needsPersonalityInUnwindInfo(F, !MF->getLandingPads().empty()))
    return;
  // The jump tables come before this point and can be in another section.
  // The unwind directives must be in the section of the procedure.
  if (MCSection *Text = MF->getSection())
    Asm->OutStreamer->switchSection(Text);
  const Function *Per = nullptr;
  if (F.hasPersonalityFn())
    Per = dyn_cast<Function>(F.getPersonalityFn()->stripPointerCasts());
  if (Per)
    TS->emitUnwindPersonality(Asm->getSymbol(Per));
  TS->emitUnwindHandlerData();
  emitExceptionTable();
  TS->emitUnwindEnd(Asm->CurrentFnSym);
}
