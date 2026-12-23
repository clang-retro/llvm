//===-- SuperHELFStreamer.cpp - SuperH ELF object streamer ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SuperHELFStreamer.h"
#include "SuperHBaseInfo.h"
#include "SuperHMCTargetDesc.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCCodeEmitter.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCSectionELF.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCSymbolELF.h"

using namespace llvm;

// The section flags of GNU as for the SH-5 (include/elf/sh.h).
static constexpr unsigned SHF_SH5_ISA32 = 0x40000000;
static constexpr unsigned SHF_SH5_ISA32_MIXED = 0x20000000;

SuperHELFStreamer::SuperHELFStreamer(MCContext &Ctx,
                                     std::unique_ptr<MCAsmBackend> TAB,
                                     std::unique_ptr<MCObjectWriter> OW,
                                     std::unique_ptr<MCCodeEmitter> Emitter,
                                     std::unique_ptr<const MCInstrInfo> MCII)
    : MCELFStreamer(Ctx, std::move(TAB), std::move(OW), std::move(Emitter)),
      MCII(std::move(MCII)) {}

SuperHELFStreamer::~SuperHELFStreamer() = default;

void SuperHELFStreamer::noteContents(RangeType Type) {
  if (!IsSH5 || Finishing)
    return;
  MCSection *Sec = getCurrentSectionOnly();
  auto [It, New] = Sections.try_emplace(Sec);
  if (New)
    SectionOrder.push_back(Sec);
  SectionState &S = It->second;
  if (S.Type == Type)
    return;
  // The range labels are not SHmedia code labels.
  MCSymbol *Here = getContext().createTempSymbol();
  MCELFStreamer::emitLabel(Here);
  if (S.Start) {
    Ranges.push_back({S.Start, Here, S.Type});
    ++S.Closed;
  }
  S.Start = Here;
  S.Type = Type;
}

void SuperHELFStreamer::emitLabel(MCSymbol *Symbol, SMLoc Loc) {
  MCELFStreamer::emitLabel(Symbol, Loc);
  // GNU as marks a label in an executable section in SHmedia mode with
  // STO_SH5_ISA32. A label in a data section stays unmarked.
  auto *Sec = static_cast<const MCSectionELF *>(getCurrentSectionOnly());
  if (IsSH5 && InSHmedia && Sec && (Sec->getFlags() & ELF::SHF_EXECINSTR)) {
    auto *ESym = static_cast<MCSymbolELF *>(Symbol);
    ESym->setOther(ESym->getOther() | ELF::STO_SH5_ISA32);
  }
}

void SuperHELFStreamer::emitInstruction(const MCInst &Inst,
                                        const MCSubtargetInfo &STI) {
  if (STI.hasFeature(SuperH::FeatureSH5)) {
    IsSH5 = true;
    const MCInstrDesc &Desc = MCII->get(Inst.getOpcode());
    // In SHcompact mode, GNU as takes all contents as SHcompact code.
    noteContents(SHII::isSHmedia(Desc) ? CRSHmedia : CRSHcompact);
  }
  MCELFStreamer::emitInstruction(Inst, STI);
}

void SuperHELFStreamer::emitBytes(StringRef Data) {
  noteData();
  MCELFStreamer::emitBytes(Data);
}

void SuperHELFStreamer::emitValueImpl(const MCExpr *Value, unsigned Size,
                                      SMLoc Loc) {
  noteData();
  MCELFStreamer::emitValueImpl(Value, Size, Loc);
}

void SuperHELFStreamer::emitFill(const MCExpr &NumBytes, uint64_t FillValue,
                                 SMLoc Loc) {
  noteData();
  MCELFStreamer::emitFill(NumBytes, FillValue, Loc);
}

void SuperHELFStreamer::emitFill(const MCExpr &NumValues, int64_t Size,
                                 int64_t Expr, SMLoc Loc) {
  noteData();
  MCELFStreamer::emitFill(NumValues, Size, Expr, Loc);
}

void SuperHELFStreamer::markSHmediaAliases() {
  // An alias of an alias needs one more pass, so repeat until no symbol
  // changes.
  bool Changed = true;
  while (Changed) {
    Changed = false;
    for (const MCSymbol &Sym : getAssembler().symbols()) {
      if (!Sym.isVariable())
        continue;
      const auto *Ref = dyn_cast<MCSymbolRefExpr>(Sym.getVariableValue());
      if (!Ref || Ref->getSpecifier())
        continue;
      const auto &Target = static_cast<const MCSymbolELF &>(Ref->getSymbol());
      auto &ESym =
          const_cast<MCSymbolELF &>(static_cast<const MCSymbolELF &>(Sym));
      if ((Target.getOther() & ELF::STO_SH5_ISA32) &&
          !(ESym.getOther() & ELF::STO_SH5_ISA32)) {
        ESym.setOther(ESym.getOther() | ELF::STO_SH5_ISA32);
        Changed = true;
      }
    }
  }
}

void SuperHELFStreamer::finishCodeRanges() {
  if (IsSH5)
    markSHmediaAliases();
  if (Sections.empty())
    return;
  Finishing = true;
  MCContext &Ctx = getContext();
  // Close the last range of each section that has more than one range, and
  // set the section flags.
  for (MCSection *Sec : SectionOrder) {
    SectionState &S = Sections[Sec];
    auto *ESec = static_cast<MCSectionELF *>(Sec);
    if (S.Closed) {
      switchSection(Sec);
      MCSymbol *End = Ctx.createTempSymbol();
      emitLabel(End);
      Ranges.push_back({S.Start, End, S.Type});
      ESec->setFlags(ESec->getFlags() | SHF_SH5_ISA32_MIXED);
    } else if (S.Type == CRSHmedia) {
      ESec->setFlags(ESec->getFlags() | SHF_SH5_ISA32);
    }
  }
  // A range is closed only in a section with more than one range.
  if (Ranges.empty())
    return;
  // Each entry: the start address (4 bytes), the size (4 bytes) and the
  // type (2 bytes).
  switchSection(
      Ctx.getELFSection(".cranges", ELF::SHT_PROGBITS, ELF::SHF_WRITE));
  for (const Range &R : Ranges) {
    emitValue(MCSymbolRefExpr::create(R.Start, Ctx), 4);
    emitValue(MCBinaryExpr::createSub(MCSymbolRefExpr::create(R.End, Ctx),
                                      MCSymbolRefExpr::create(R.Start, Ctx),
                                      Ctx),
              4);
    emitIntValue(R.Type, 2);
  }
}
