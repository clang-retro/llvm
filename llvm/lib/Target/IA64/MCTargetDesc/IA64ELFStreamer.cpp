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
// earlier). A branch ends its bundle, because a call returns to the next
// bundle.
//
//===----------------------------------------------------------------------===//

#include "IA64ELFStreamer.h"
#include "IA64MCTargetDesc.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCCodeEmitter.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;
using namespace llvm::IA64;

namespace {

/// A bundle template: the unit of each slot and the stops. Bit K of Stops is
/// a stop after slot K. In an MLX bundle, slot 1 is UnitLX and holds the L and
/// X parts of one instruction.
struct Template {
  uint8_t Code;
  UnitKind Slots[3];
  uint8_t Stops;
};

const Template Templates[] = {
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
  if (Inst == UnitA)
    return Slot == UnitM || Slot == UnitI;
  return Inst == Slot;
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
static Fill fillBundle(const QueueT &Queue, size_t First, const Template &T) {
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
    if (!Ended && !StopDue && Pos != Queue.size() &&
        fits(Queue[Pos].Enc.Unit, U)) {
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

void IA64ELFStreamer::flushBundles() {
  if (Queue.empty())
    return;
  // Each written sequence ends a group: see the comment in the header.
  Queue.back().StopAfter = true;

  std::vector<Pending> Work;
  Work.swap(Queue);
  const MCSubtargetInfo &STI = *QueueSTI;

  size_t Pos = 0;
  while (Pos != Work.size()) {
    const Template *Best = nullptr;
    Fill BestFill;
    for (const Template &T : Templates) {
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

    MCInst Bundle;
    Bundle.setOpcode(IA64::BUNDLE128);
    Bundle.addOperand(MCOperand::createImm(Best->Code));
    uint64_t Slots[3];
    for (unsigned S = 0; S != 3; ++S) {
      int Idx = BestFill.Assign[S];
      if (Idx >= 0) {
        Slots[S] = Work[Idx].Enc.Unit == UnitLX ? Work[Idx].Enc.LSlot
                                                : Work[Idx].Enc.Slot;
      } else if (S == 2 && Best->Slots[1] == UnitLX) {
        Slots[S] = Work[BestFill.Assign[1]].Enc.Slot;
      } else {
        Slots[S] = Best->Slots[S] == UnitB ? NopB : NopMIF;
      }
    }
    for (unsigned S = 0; S != 3; ++S)
      Bundle.addOperand(MCOperand::createImm(int64_t(Slots[S])));
    for (unsigned S = 0; S != 3; ++S) {
      int Idx = BestFill.Assign[S];
      if (Idx < 0)
        continue;
      for (auto &[Expr, Kind] : Work[Idx].Enc.Fixups) {
        Bundle.addOperand(MCOperand::createImm(int64_t(Kind) | (S << 16)));
        Bundle.addOperand(MCOperand::createExpr(Expr));
      }
    }
    MCELFStreamer::emitInstruction(Bundle, STI);
    Pos += BestFill.Count;
  }
}

void IA64ELFStreamer::emitInstruction(const MCInst &Inst,
                                      const MCSubtargetInfo &STI) {
  if (Inst.getOpcode() == IA64::STOP) {
    // A stop with no kept instruction follows a written sequence, which
    // already ends with a stop.
    if (!Queue.empty())
      Queue.back().StopAfter = true;
    return;
  }
  // Data must not come between the instructions of a bundle.
  if (QueueSTI && QueueSTI != &STI)
    flushBundles();
  QueueSTI = &STI;
  Queue.push_back({getIA64Emitter().encodeSlot(Inst), false});
}

void IA64ELFStreamer::emitLabel(MCSymbol *Symbol, SMLoc Loc) {
  flushBundles();
  MCELFStreamer::emitLabel(Symbol, Loc);
}

void IA64ELFStreamer::changeSection(MCSection *Section, uint32_t Subsection) {
  flushBundles();
  MCELFStreamer::changeSection(Section, Subsection);
}

void IA64ELFStreamer::emitBytes(StringRef Data) {
  flushBundles();
  MCELFStreamer::emitBytes(Data);
}

void IA64ELFStreamer::emitValueImpl(const MCExpr *Value, unsigned Size,
                                    SMLoc Loc) {
  flushBundles();
  MCELFStreamer::emitValueImpl(Value, Size, Loc);
}

void IA64ELFStreamer::emitFill(const MCExpr &NumBytes, uint64_t FillValue,
                               SMLoc Loc) {
  flushBundles();
  MCELFStreamer::emitFill(NumBytes, FillValue, Loc);
}

void IA64ELFStreamer::emitFill(const MCExpr &NumValues, int64_t Size,
                               int64_t Expr, SMLoc Loc) {
  flushBundles();
  MCELFStreamer::emitFill(NumValues, Size, Expr, Loc);
}

void IA64ELFStreamer::emitValueToAlignment(Align Alignment, int64_t Fill,
                                           uint8_t FillLen,
                                           unsigned MaxBytesToEmit) {
  flushBundles();
  MCELFStreamer::emitValueToAlignment(Alignment, Fill, FillLen, MaxBytesToEmit);
}

void IA64ELFStreamer::emitCodeAlignment(Align Alignment,
                                        const MCSubtargetInfo &STI,
                                        unsigned MaxBytesToEmit) {
  flushBundles();
  // A bundle is 16 bytes: code is never less aligned than that.
  MCELFStreamer::emitCodeAlignment(std::max(Alignment, Align(16)), STI,
                                   MaxBytesToEmit);
}

IA64TargetELFStreamer::IA64TargetELFStreamer(MCStreamer &S,
                                             const MCSubtargetInfo &STI)
    : IA64TargetStreamer(S) {
  // LP64 objects (the only ABI of this back end).
  auto &W = static_cast<MCELFStreamer &>(S).getWriter();
  W.setELFHeaderEFlags(ELF::EF_IA_64_ABI64);
}

void IA64TargetELFStreamer::finish() {
  static_cast<IA64ELFStreamer &>(getStreamer()).flushBundles();
}

MCELFStreamer *
llvm::createIA64ELFStreamer(MCContext &Context,
                            std::unique_ptr<MCAsmBackend> TAB,
                            std::unique_ptr<MCObjectWriter> OW,
                            std::unique_ptr<MCCodeEmitter> Emitter) {
  return new IA64ELFStreamer(Context, std::move(TAB), std::move(OW),
                             std::move(Emitter));
}
