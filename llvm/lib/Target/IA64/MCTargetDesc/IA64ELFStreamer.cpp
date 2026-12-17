//===-- IA64ELFStreamer.cpp - IA-64 ELF object streamer -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Bundle packing. The streamer keeps the instructions in their order and
// fills one bundle at a time. For each bundle it tries every template and
// takes the one that holds the most instructions. An instruction goes in the
// next slot whose unit it can use; the slots that it skips get nops. A stop
// after an instruction must be on a template stop before the next
// instruction (an extra template stop is allowed: it only ends a group
// earlier). A call ends its bundle, because it returns to the next
// bundle.
//
// Unwind information: see the header. The format of the unwind table entry
// and of the information block is that of GNU as.
//
//===----------------------------------------------------------------------===//

#include "IA64ELFStreamer.h"
#include "IA64MCAsmInfo.h"
#include "IA64MCTargetDesc.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCCodeEmitter.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCSectionELF.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCSymbolELF.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;
using namespace llvm::IA64;

namespace {

const BundleTemplate Templates[] = {
    {0x00, {UnitM, UnitI, UnitI}, 0},   {0x01, {UnitM, UnitI, UnitI}, 4},
    {0x02, {UnitM, UnitI, UnitI}, 2},   {0x03, {UnitM, UnitI, UnitI}, 6},
    {0x04, {UnitM, UnitLX, UnitLX}, 0}, {0x05, {UnitM, UnitLX, UnitLX}, 4},
    {0x08, {UnitM, UnitM, UnitI}, 0},   {0x09, {UnitM, UnitM, UnitI}, 4},
    {0x0a, {UnitM, UnitM, UnitI}, 1},   {0x0b, {UnitM, UnitM, UnitI}, 5},
    {0x0c, {UnitM, UnitF, UnitI}, 0},   {0x0d, {UnitM, UnitF, UnitI}, 4},
    {0x0e, {UnitM, UnitM, UnitF}, 0},   {0x0f, {UnitM, UnitM, UnitF}, 4},
    {0x10, {UnitM, UnitI, UnitB}, 0},   {0x11, {UnitM, UnitI, UnitB}, 4},
    {0x12, {UnitM, UnitB, UnitB}, 0},   {0x13, {UnitM, UnitB, UnitB}, 4},
    {0x16, {UnitB, UnitB, UnitB}, 0},   {0x17, {UnitB, UnitB, UnitB}, 4},
    {0x18, {UnitM, UnitM, UnitB}, 0},   {0x19, {UnitM, UnitM, UnitB}, 4},
    {0x1c, {UnitM, UnitF, UnitB}, 0},   {0x1d, {UnitM, UnitF, UnitB}, 4},
};

/// True if an instruction of unit \p Inst can go in a slot of unit \p Slot.
bool fits(UnitKind Inst, UnitKind Slot) {
  switch (Inst) {
  case UnitA:
    return Slot == UnitM || Slot == UnitI;
  case UnitAny:
    return Slot != UnitLX;
  case UnitMIF:
    return Slot == UnitM || Slot == UnitI || Slot == UnitF;
  case UnitMI:
    return Slot == UnitM || Slot == UnitI;
  default:
    return Inst == Slot;
  }
}

/// The result of filling one bundle with one template.
struct Fill {
  /// The number of kept instructions that the bundle takes.
  unsigned Count = 0;
  /// For each slot, the index of its instruction in the queue, or -1 for a
  /// nop. For MLX, slot 1 has the instruction and slot 2 is -1.
  int Assign[3] = {-1, -1, -1};
};

} // end anonymous namespace

IA64ELFStreamer::IA64ELFStreamer(MCContext &Context,
                                 std::unique_ptr<MCAsmBackend> TAB,
                                 std::unique_ptr<MCObjectWriter> OW,
                                 std::unique_ptr<MCCodeEmitter> Emitter)
    : MCELFStreamer(Context, std::move(TAB), std::move(OW),
                    std::move(Emitter)) {}

IA64MCCodeEmitter &IA64ELFStreamer::getIA64Emitter() {
  return static_cast<IA64MCCodeEmitter &>(getAssembler().getEmitter());
}

/// Fill one bundle that starts with queue entry \p First by template \p T.
/// Count is 0 if the template cannot keep the stops of the instructions.
template <typename QueueT>
static Fill fillBundle(const QueueT &Queue, size_t First,
                       const BundleTemplate &T) {
  Fill F;
  size_t Pos = First;
  // A stop is due before the next instruction.
  bool StopDue = false;
  bool Ended = false;
  for (unsigned Slot = 0; Slot != 3; ++Slot) {
    UnitKind U = T.Slots[Slot];
    if (U == UnitLX) {
      // Slots 1 and 2 of MLX: an L+X instruction, else this template is
      // not usable here (there is no nop.x in this streamer).
      if (Ended || Pos == Queue.size() || StopDue ||
          Queue[Pos].Enc.Unit != UnitLX)
        return Fill();
      F.Assign[1] = int(Pos);
      StopDue = Queue[Pos].StopAfter;
      ++Pos;
      if (T.Stops & 4)
        StopDue = false;
      break;
    }
    // A loop branch goes only in slot 2; the slots before it get nops.
    if (!Ended && !StopDue && Pos != Queue.size() &&
        fits(Queue[Pos].Enc.Unit, U) &&
        (Slot == 2 || !Queue[Pos].Enc.LastSlot)) {
      F.Assign[Slot] = int(Pos);
      StopDue = Queue[Pos].StopAfter;
      Ended = Queue[Pos].Enc.IsBranch;
      ++Pos;
    }
    if (T.Stops & (1u << Slot))
      StopDue = false;
  }
  if (StopDue)
    return Fill();
  F.Count = unsigned(Pos - First);
  return F;
}

void IA64ELFStreamer::emitBundle(const BundleTemplate &T, const int Assign[3],
                                 ArrayRef<Pending> Work,
                                 const MCSubtargetInfo &STI) {
  MCInst Bundle;
  Bundle.setOpcode(IA64::BUNDLE128);
  Bundle.addOperand(MCOperand::createImm(T.Code));
  uint64_t Slots[3];
  for (unsigned S = 0; S != 3; ++S) {
    int Idx = Assign[S];
    if (Idx >= 0) {
      UnitKind U = Work[Idx].Enc.Unit;
      Slots[S] = U == UnitLX ? Work[Idx].Enc.LSlot : Work[Idx].Enc.Slot;
      if (U == UnitMI && T.Slots[S] == UnitM)
        Slots[S] |= MUnitBit;
    } else if (S == 2 && T.Slots[1] == UnitLX) {
      Slots[S] = Work[Assign[1]].Enc.Slot;
    } else {
      Slots[S] = T.Slots[S] == UnitB ? NopB : NopMIF;
    }
  }
  for (unsigned S = 0; S != 3; ++S)
    Bundle.addOperand(MCOperand::createImm(int64_t(Slots[S])));
  // The unwind directives before these instructions get their slots.
  if (Proc && CurOffset && getCurrentSectionOnly() == Proc->Section) {
    uint64_t Base = procSlot();
    for (unsigned S = 0; S != 3; ++S) {
      int Idx = Assign[S];
      if (Idx < 0)
        continue;
      Proc->Unwind.resolve(Work[Idx].Seq, Proc->NextFree, Base + S);
      // An L+X instruction uses slots 1 and 2.
      Proc->NextFree = Base + (Work[Idx].Enc.Unit == UnitLX ? 3 : S + 1);
    }
  }
  for (unsigned S = 0; S != 3; ++S) {
    int Idx = Assign[S];
    if (Idx < 0)
      continue;
    for (auto &[Expr, Kind] : Work[Idx].Enc.Fixups) {
      Bundle.addOperand(MCOperand::createImm(int64_t(Kind) | (S << 16)));
      Bundle.addOperand(MCOperand::createExpr(Expr));
    }
  }
  // A bundle must be at a 16-byte address.
  getCurrentSectionOnly()->ensureMinAlignment(Align(16));
  MCELFStreamer::emitInstruction(Bundle, STI);
  advance(16);
}

/// Return the template with the slots of \p T and a stop at its end.
static const BundleTemplate *withEndStop(const BundleTemplate *T) {
  for (const BundleTemplate &U : Templates)
    if (U.Stops == (T->Stops | 4) && U.Slots[0] == T->Slots[0] &&
        U.Slots[1] == T->Slots[1] && U.Slots[2] == T->Slots[2])
      return &U;
  llvm_unreachable("each template has a form with a stop at its end");
}

/// Write the held bundle and its labels.
void IA64ELFStreamer::releaseHeld() {
  if (!Held)
    return;
  HeldBundle H = std::move(*Held);
  Held.reset();
  emitBundle(*H.Template, H.Assign, H.Items, *H.STI);
  SmallVector<std::pair<MCSymbol *, SMLoc>, 2> Labels;
  Labels.swap(HeldLabels);
  for (auto [Sym, Loc] : Labels)
    MCELFStreamer::emitLabel(Sym, Loc);
}

/// Pack the kept instructions into bundles; with Hold, keep the last one.
void IA64ELFStreamer::packBundles(bool Hold) {
  // The instructions of an open explicit bundle wait for its '}'.
  if (Explicit)
    return;
  bool ClosedStop = Closed && Closed->EndStop;
  emitClosedBundle();
  if (Queue.empty()) {
    GroupBreaks += ClosedStop;
    return;
  }
  // A written sequence ends a group, except before a label (see the comment
  // in the header).
  if (!Hold) {
    Queue.back().StopAfter = true;
    ++GroupBreaks;
  }

  std::vector<Pending> Work;
  Work.swap(Queue);
  const MCSubtargetInfo &STI = *QueueSTI;

  size_t Pos = 0;
  while (Pos != Work.size()) {
    const BundleTemplate *Best = nullptr;
    Fill BestFill;
    for (const BundleTemplate &T : Templates) {
      Fill F = fillBundle(Work, Pos, T);
      if (F.Count == 0)
        continue;
      // More instructions first; then fewer stops, for larger groups.
      if (!Best || F.Count > BestFill.Count ||
          (F.Count == BestFill.Count &&
           llvm::popcount(T.Stops) < llvm::popcount(Best->Stops))) {
        Best = &T;
        BestFill = F;
      }
    }
    if (!Best)
      report_fatal_error("IA-64: no bundle template fits the instructions");

    if (Hold && Pos + BestFill.Count == Work.size()) {
      // Keep the last bundle, with its own copy of its instructions.
      HeldBundle H{Best, {-1, -1, -1}, {}, &STI};
      for (unsigned S = 0; S != 3; ++S) {
        int Idx = BestFill.Assign[S];
        if (Idx < 0)
          continue;
        H.Assign[S] = int(H.Items.size());
        H.Items.push_back(Work[Idx]);
      }
      Held = std::move(H);
    } else {
      emitBundle(*Best, BestFill.Assign, Work, STI);
    }
    Pos += BestFill.Count;
  }
}

void IA64ELFStreamer::emitInstruction(const MCInst &Inst,
                                      const MCSubtargetInfo &STI) {
  if (Inst.getOpcode() == IA64::STOP) {
    // A stop right after a label ends the bundle held before the label.
    if (Queue.empty() && Held) {
      Held->Template = withEndStop(Held->Template);
      ++GroupBreaks;
      return;
    }
    // A stop right after '}' ends the explicit bundle. Otherwise a stop with
    // no kept instruction follows a written sequence, which already ends
    // with a stop.
    if (Queue.empty() && Closed)
      Closed->EndStop = true;
    else if (!Queue.empty())
      Queue.back().StopAfter = true;
    return;
  }
  releaseHeld();
  if (!Explicit)
    emitClosedBundle();
  // Data must not come between the instructions of a bundle.
  if (QueueSTI && QueueSTI != &STI)
    flushBundles();
  QueueSTI = &STI;
  Queue.push_back({getIA64Emitter().encodeSlot(Inst), false, NextSeq++});
}

void IA64ELFStreamer::emitLabel(MCSymbol *Symbol, SMLoc Loc) {
  // A label does not end the instruction group: keep the last bundle, so
  // that a ';;' after the label can still end the group there.
  if (!Explicit && !Queue.empty() && !Closed) {
    releaseHeld();
    packBundles(/*Hold=*/true);
  } else if (!Held) {
    flushBundles();
  }
  if (Held)
    HeldLabels.push_back({Symbol, Loc});
  else
    MCELFStreamer::emitLabel(Symbol, Loc);
}

void IA64ELFStreamer::changeSection(MCSection *Section, uint32_t Subsection) {
  endGroup();
  flushBundles();
  // Keep the offset of each section. A subsection has no known offset.
  auto [Cur, CurSub] = getCurrentSection();
  if (Cur)
    SectionOffsets[Cur] = CurSub ? std::nullopt : CurOffset;
  MCELFStreamer::changeSection(Section, Subsection);
  auto It = SectionOffsets.find(Section);
  CurOffset =
      It == SectionOffsets.end() ? std::optional<uint64_t>(0) : It->second;
  if (Subsection)
    CurOffset.reset();
}

void IA64ELFStreamer::advance(std::optional<uint64_t> Bytes) {
  if (CurOffset && Bytes) {
    *CurOffset += *Bytes;
    return;
  }
  CurOffset.reset();
  if (Proc && getCurrentSectionOnly() == Proc->Section)
    Proc->OffsetLost = true;
}

void IA64ELFStreamer::advanceToAlignment(Align A, unsigned MaxBytes) {
  if (!CurOffset)
    return;
  uint64_t Pad = offsetToAlignment(*CurOffset, A);
  if (MaxBytes && Pad > MaxBytes)
    Pad = 0;
  *CurOffset += Pad;
}

void IA64ELFStreamer::emitBytes(StringRef Data) {
  flushBundles();
  MCELFStreamer::emitBytes(Data);
  advance(Data.size());
}

void IA64ELFStreamer::emitValueImpl(const MCExpr *Value, unsigned Size,
                                    SMLoc Loc) {
  flushBundles();
  MCELFStreamer::emitValueImpl(Value, Size, Loc);
  advance(Size);
}

void IA64ELFStreamer::emitFill(const MCExpr &NumBytes, uint64_t FillValue,
                               SMLoc Loc) {
  flushBundles();
  MCELFStreamer::emitFill(NumBytes, FillValue, Loc);
  int64_t N;
  advance(NumBytes.evaluateAsAbsolute(N) && N >= 0 ? std::optional<uint64_t>(N)
                                                   : std::nullopt);
}

void IA64ELFStreamer::emitFill(const MCExpr &NumValues, int64_t Size,
                               int64_t Expr, SMLoc Loc) {
  flushBundles();
  MCELFStreamer::emitFill(NumValues, Size, Expr, Loc);
  int64_t N;
  advance(NumValues.evaluateAsAbsolute(N) && N >= 0 && Size >= 0
              ? std::optional<uint64_t>(N * Size)
              : std::nullopt);
}

void IA64ELFStreamer::emitValueToAlignment(Align Alignment, int64_t Fill,
                                           uint8_t FillLen,
                                           unsigned MaxBytesToEmit) {
  flushBundles();
  MCELFStreamer::emitValueToAlignment(Alignment, Fill, FillLen, MaxBytesToEmit);
  advanceToAlignment(Alignment, MaxBytesToEmit);
}

void IA64ELFStreamer::emitCodeAlignment(Align Alignment,
                                        const MCSubtargetInfo &STI,
                                        unsigned MaxBytesToEmit) {
  flushBundles();
  // A bundle is 16 bytes: code is never less aligned than that.
  Alignment = std::max(Alignment, Align(16));
  MCELFStreamer::emitCodeAlignment(Alignment, STI, MaxBytesToEmit);
  advanceToAlignment(Alignment, MaxBytesToEmit);
}

void IA64ELFStreamer::beginProc() {
  flushBundles();
  if (Proc) {
    getContext().reportError(SMLoc(), ".proc inside a procedure: use .endp "
                                      "first");
    return;
  }
  MCSymbol *Begin = getContext().createTempSymbol();
  emitLabel(Begin);
  Proc = Procedure{IA64::UnwindProc(), getCurrentSectionOnly(),
                   CurOffset.value_or(0), Begin, !CurOffset};
}

void IA64ELFStreamer::addUnwindEvent(IA64::UnwindProc::EventKind Kind,
                                     uint64_t Value, IA64::UnwindSaved Saved) {
  if (!Proc) {
    getContext().reportError(SMLoc(), "an unwind directive must be between "
                                      ".proc and .endp");
    return;
  }
  Proc->Unwind.addEvent(Kind, NextSeq, Value, Saved);
}

void IA64ELFStreamer::endProc() {
  MCContext &Ctx = getContext();
  if (!Proc) {
    Ctx.reportError(SMLoc(), ".endp without .proc");
    return;
  }
  if (Explicit)
    Ctx.reportError(SMLoc(), ".endp inside a bundle: '}' is missing");
  flushBundles();
  MCSymbol *End = Ctx.createTempSymbol();
  emitLabel(End);
  if (Proc->Unwind.hasRegion())
    emitUnwindEntry(End);
  Proc.reset();
}

void IA64ELFStreamer::emitUnwindEntry(MCSymbol *End) {
  MCContext &Ctx = getContext();
  if (getCurrentSectionOnly() != Proc->Section) {
    Ctx.reportError(SMLoc(), ".endp is not in the section of its .proc");
    return;
  }
  if (Proc->OffsetLost || !CurOffset) {
    Ctx.reportError(SMLoc(), "the unwind information needs the size of the "
                             "procedure, but it has data of unknown size");
    return;
  }
  SmallVector<uint8_t, 64> Info;
  std::string Err = Proc->Unwind.encode(procSlot(), Info);
  if (!Err.empty()) {
    Ctx.reportError(SMLoc(), Err);
    return;
  }

  // The sections of the text section .text.foo are .IA_64.unwind.text.foo
  // and .IA_64.unwind_info.text.foo, in the same group. For .text the names
  // have no suffix.
  auto &Text = static_cast<MCSectionELF &>(*Proc->Section);
  StringRef Suffix = Text.getName() == ".text" ? "" : Text.getName();
  const MCSymbolELF *Group = Text.getGroup();
  unsigned GroupFlag = Group ? ELF::SHF_GROUP : 0;
  MCSectionELF *InfoSec =
      Ctx.getELFSection(".IA_64.unwind_info" + Suffix, ELF::SHT_PROGBITS,
                        ELF::SHF_ALLOC | GroupFlag, 0, Group, /*IsComdat=*/true,
                        Text.getUniqueID(), nullptr);
  MCSectionELF *TableSec = Ctx.getELFSection(
      ".IA_64.unwind" + Suffix, ELF::SHT_IA_64_UNWIND,
      ELF::SHF_ALLOC | ELF::SHF_LINK_ORDER | GroupFlag, 0, Group,
      /*IsComdat=*/true, Text.getUniqueID(),
      static_cast<const MCSymbolELF *>(Text.getBeginSymbol()));

  pushSection();
  switchSection(InfoSec);
  emitValueToAlignment(Align(8));
  MCSymbol *InfoSym = Ctx.createTempSymbol();
  emitLabel(InfoSym);
  emitBytes(toStringRef(Info));

  // The entry: the start and the end of the procedure and its information,
  // each relative to the segment base.
  switchSection(TableSec);
  emitValueToAlignment(Align(8));
  for (MCSymbol *Sym : {Proc->Begin, End, InfoSym})
    emitValue(MCSpecifierExpr::create(MCSymbolRefExpr::create(Sym, Ctx),
                                      IA64::S_SEGREL, Ctx),
              8);
  popSection();
}

void IA64ELFStreamer::endGroup() {
  if (Held) {
    Held->Template = withEndStop(Held->Template);
    ++GroupBreaks;
  }
  if (Closed)
    Closed->EndStop = true;
}

void IA64ELFStreamer::beginExplicitBundle() {
  flushBundles();
  Explicit = true;
  ExplicitTemplate = -1;
}

void IA64ELFStreamer::endExplicitBundle() {
  Explicit = false;
  Closed = ClosedBundle{ExplicitTemplate, std::move(Queue), false};
  Queue.clear();
}

void IA64ELFStreamer::emitClosedBundle() {
  if (!Closed)
    return;
  ClosedBundle CB = std::move(*Closed);
  Closed.reset();
  MCContext &Ctx = getContext();
  if (CB.Items.empty()) {
    Ctx.reportError(SMLoc(), "a bundle needs at least one instruction");
    return;
  }
  if (CB.Template < 0) {
    Ctx.reportError(SMLoc(), "a bundle needs a template, such as .mii");
    return;
  }
  const BundleTemplate *Layout = nullptr;
  for (const BundleTemplate &T : Templates)
    if (T.Code == unsigned(CB.Template))
      Layout = &T;
  assert(Layout && "the parser gives only known templates");

  // Put the instructions in the slots in their order. A stop after an
  // instruction selects a template with a stop there.
  int Assign[3] = {-1, -1, -1};
  unsigned Stops = CB.EndStop ? 4 : 0;
  size_t Pos = 0;
  for (unsigned Slot = 0; Slot != 3 && Pos != CB.Items.size(); ++Slot) {
    const Pending &P = CB.Items[Pos];
    if (!fits(P.Enc.Unit, Layout->Slots[Slot])) {
      Ctx.reportError(SMLoc(), "an instruction does not fit its slot in the "
                               "bundle template");
      return;
    }
    if (P.Enc.LastSlot && Slot != 2) {
      Ctx.reportError(SMLoc(), "a loop branch must be in slot 2 of a bundle");
      return;
    }
    Assign[Slot] = int(Pos++);
    if (Layout->Slots[Slot] == UnitLX) {
      if (P.StopAfter)
        Stops |= 4;
      break;
    }
    if (P.StopAfter)
      Stops |= Slot == 2 ? 4 : 1u << Slot;
  }
  if (Pos != CB.Items.size()) {
    Ctx.reportError(SMLoc(), "too many instructions in a bundle");
    return;
  }
  if (Layout->Slots[1] == UnitLX && Assign[1] < 0) {
    Ctx.reportError(SMLoc(), "an .mlx bundle needs movl or brl");
    return;
  }
  for (const BundleTemplate &T : Templates)
    if (std::equal(T.Slots, T.Slots + 3, Layout->Slots) && T.Stops == Stops) {
      emitBundle(T, Assign, CB.Items, *QueueSTI);
      return;
    }
  Ctx.reportError(SMLoc(), "the bundle template has no stop at that place");
}

IA64TargetELFStreamer::IA64TargetELFStreamer(MCStreamer &S,
                                             const MCSubtargetInfo &STI)
    : IA64TargetStreamer(S) {
  // LP64 objects (the only ABI of this back end).
  auto &W = static_cast<MCELFStreamer &>(S).getWriter();
  W.setELFHeaderEFlags(ELF::EF_IA_64_ABI64);
}

/// Forward the count of group ends to the object streamer.
unsigned IA64TargetELFStreamer::getGroupBreaks() {
  return getIA64Streamer().getGroupBreaks();
}

IA64ELFStreamer &IA64TargetELFStreamer::getIA64Streamer() {
  return static_cast<IA64ELFStreamer &>(getStreamer());
}

void IA64TargetELFStreamer::emitBundleBegin() {
  getIA64Streamer().beginExplicitBundle();
}

void IA64TargetELFStreamer::emitBundleTemplate(unsigned Code) {
  getIA64Streamer().setExplicitTemplate(Code);
}

void IA64TargetELFStreamer::emitBundleEnd() {
  getIA64Streamer().endExplicitBundle();
}

void IA64TargetELFStreamer::emitProc(const MCSymbol *) {
  getIA64Streamer().beginProc();
}

void IA64TargetELFStreamer::emitEndP(const MCSymbol *) {
  getIA64Streamer().endProc();
}

void IA64TargetELFStreamer::emitPrologueDirective() {
  getIA64Streamer().addUnwindEvent(UnwindProc::EventKind::Prologue);
}

void IA64TargetELFStreamer::emitSave(StringRef Saved, StringRef Reg) {
  std::optional<UnwindSaved> What = parseUnwindSaved(Saved);
  unsigned GR;
  if (!What || !Reg.consume_front("r") || Reg.getAsInteger(10, GR) ||
      GR > 127) {
    getContext().reportError(SMLoc(), "unsupported unwind save of " + Saved +
                                          " to " + Reg);
    return;
  }
  getIA64Streamer().addUnwindEvent(UnwindProc::EventKind::Save, GR, *What);
}

void IA64TargetELFStreamer::emitFFrame(int64_t Size) {
  if (Size < 0) {
    getContext().reportError(SMLoc(), "the .fframe size must not be negative");
    return;
  }
  getIA64Streamer().addUnwindEvent(UnwindProc::EventKind::FFrame,
                                   uint64_t(Size));
}

void IA64TargetELFStreamer::emitBody() {
  getIA64Streamer().addUnwindEvent(UnwindProc::EventKind::Body);
}

void IA64TargetELFStreamer::emitLabelState(unsigned N) {
  getIA64Streamer().addUnwindEvent(UnwindProc::EventKind::LabelState, N);
}

void IA64TargetELFStreamer::emitCopyState(unsigned N) {
  getIA64Streamer().addUnwindEvent(UnwindProc::EventKind::CopyState, N);
}

void IA64TargetELFStreamer::emitRestoreSP(unsigned ECount) {
  getIA64Streamer().addUnwindEvent(UnwindProc::EventKind::Restore, ECount);
}

void IA64TargetELFStreamer::finish() {
  IA64ELFStreamer &S = getIA64Streamer();
  S.endGroup();
  S.flushBundles();
  if (S.inProc())
    getContext().reportError(SMLoc(), "a .proc has no .endp");
}

MCELFStreamer *
llvm::createIA64ELFStreamer(MCContext &Context,
                            std::unique_ptr<MCAsmBackend> TAB,
                            std::unique_ptr<MCObjectWriter> OW,
                            std::unique_ptr<MCCodeEmitter> Emitter) {
  return new IA64ELFStreamer(Context, std::move(TAB), std::move(OW),
                             std::move(Emitter));
}
