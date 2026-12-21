//===-- IA64TargetStreamer.cpp - IA64 Target Streamer Methods ------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file provides IA64 specific target streamer methods: the textual form of
// the IA-64 unwind directives. See IA64TargetStreamer.h for the rationale.
//
//===----------------------------------------------------------------------===//

#include "IA64TargetStreamer.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/Support/FormattedStream.h"

using namespace llvm;

// pin vtable to this file
IA64TargetStreamer::IA64TargetStreamer(MCStreamer &S) : MCTargetStreamer(S) {}

void IA64TargetStreamer::anchor() {}

IA64TargetAsmStreamer::IA64TargetAsmStreamer(MCStreamer &S,
                                             formatted_raw_ostream &OS)
    : IA64TargetStreamer(S), OS(OS) {}

// gas references IA-64 symbols with a trailing '#' (to disambiguate them from
// register names); the function labels are printed that way too, so the .proc /
// .endp operands must match.
void IA64TargetAsmStreamer::emitProc(const MCSymbol *Sym) {
  OS << "\t.proc\t" << Sym->getName() << "#\n";
}

void IA64TargetAsmStreamer::emitEndP(const MCSymbol *Sym) {
  OS << "\t.endp";
  if (Sym)
    OS << '\t' << Sym->getName() << '#';
  OS << '\n';
}

void IA64TargetAsmStreamer::emitPrologueDirective() { OS << "\t.prologue\n"; }

void IA64TargetAsmStreamer::emitSave(StringRef Saved, StringRef Reg) {
  OS << "\t.save\t" << Saved << ", " << Reg << '\n';
}

void IA64TargetAsmStreamer::emitFFrame(int64_t Size) {
  OS << "\t.fframe\t" << Size << '\n';
}

void IA64TargetAsmStreamer::emitBody() { OS << "\t.body\n"; }

void IA64TargetAsmStreamer::emitLabelState(unsigned N) {
  OS << "\t.label_state\t" << N << '\n';
}

void IA64TargetAsmStreamer::emitCopyState(unsigned N) {
  OS << "\t.copy_state\t" << N << '\n';
}

void IA64TargetAsmStreamer::emitRestoreSP(unsigned ECount) {
  OS << "\t.restore\tsp";
  if (ECount)
    OS << ", " << ECount;
  OS << '\n';
}

void IA64TargetAsmStreamer::emitVFrame(StringRef Reg) {
  OS << "\t.vframe\t" << Reg << '\n';
}

void IA64TargetAsmStreamer::emitSpill(StringRef Reg, int64_t Offset,
                                      bool PSPRel) {
  OS << (PSPRel ? "\t.spillpsp\t" : "\t.spillsp\t") << Reg << ", " << Offset
     << '\n';
}

void IA64TargetAsmStreamer::emitPersonality(const MCSymbol *Sym) {
  OS << "\t.personality\t" << Sym->getName() << "#\n";
}

void IA64TargetAsmStreamer::emitHandlerData() { OS << "\t.handlerdata\n"; }

void IA64TargetAsmStreamer::emitBundleBegin() { OS << "\t{"; }

void IA64TargetAsmStreamer::emitBundleTemplate(unsigned Code) {
  switch (Code) {
  case 0x00:
    OS << " .mii";
    break;
  case 0x04:
    OS << " .mlx";
    break;
  case 0x08:
    OS << " .mmi";
    break;
  case 0x0c:
    OS << " .mfi";
    break;
  case 0x0e:
    OS << " .mmf";
    break;
  case 0x10:
    OS << " .mib";
    break;
  case 0x12:
    OS << " .mbb";
    break;
  case 0x16:
    OS << " .bbb";
    break;
  case 0x18:
    OS << " .mmb";
    break;
  case 0x1c:
    OS << " .mfb";
    break;
  }
}

void IA64TargetAsmStreamer::emitBundleEnd() { OS << "\n\t}\n"; }
