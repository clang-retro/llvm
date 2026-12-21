//===-- IA64UnwindInfo.cpp - IA-64 unwind descriptors ---------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The descriptor formats are those of the Itanium Software Conventions and
// Runtime Architecture Guide, appendix B. The descriptors of a region come in
// the order of their directives, as GNU as writes them.
//
//===----------------------------------------------------------------------===//

#include "IA64UnwindInfo.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/LEB128.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;
using namespace llvm::IA64;

std::optional<UnwindSaved> IA64::parseUnwindSaved(StringRef Name) {
  return StringSwitch<std::optional<UnwindSaved>>(Name)
      .Case("rp", UnwindSaved::RP)
      .Case("ar.pfs", UnwindSaved::PFS)
      .Case("pr", UnwindSaved::Preds)
      .Case("ar.lc", UnwindSaved::LC)
      .Case("ar.unat", UnwindSaved::UNAT)
      .Case("ar.fpsr", UnwindSaved::FPSR)
      .Default(std::nullopt);
}

/// Get the 'r' field of the P3 descriptor that saves \p S to a general
/// register (rp_gr, pfs_gr and the others).
static unsigned getGRSaveCode(UnwindSaved S) {
  switch (S) {
  case UnwindSaved::RP:
    return 1;
  case UnwindSaved::PFS:
    return 2;
  case UnwindSaved::Preds:
    return 3;
  case UnwindSaved::UNAT:
    return 4;
  case UnwindSaved::LC:
    return 5;
  case UnwindSaved::FPSR:
    return 10;
  }
  return 0;
}

void UnwindProc::addEvent(EventKind Kind, uint64_t Seq, uint64_t Value,
                          UnwindSaved Saved, int64_t Offset, bool PSPRel) {
  if (Kind == EventKind::Prologue || Kind == EventKind::Body)
    HasRegion = true;
  Events.push_back({Kind, Saved, Value, Offset, PSPRel, Seq});
}

void UnwindProc::resolve(uint64_t Seq, uint64_t Point, uint64_t Slot) {
  size_t End = FirstUnresolved;
  size_t AfterRegion = FirstUnresolved;
  for (; End != Events.size() && Events[End].Seq <= Seq; ++End)
    if (Events[End].Kind == EventKind::Prologue ||
        Events[End].Kind == EventKind::Body)
      AfterRegion = End + 1;
  for (size_t I = FirstUnresolved; I != End; ++I)
    Events[I].Time = I < AfterRegion ? Point : Slot;
  FirstUnresolved = End;
}

/// Append \p V to \p Out in ULEB128 form.
static void appendULEB(SmallVectorImpl<uint8_t> &Out, uint64_t V) {
  uint8_t Buf[16];
  unsigned N = encodeULEB128(V, Buf);
  Out.append(Buf, Buf + N);
}

/// Append a B1 (label < 32) or B4 descriptor for label_state (\p Copy is
/// false) or copy_state.
static void appendLabel(SmallVectorImpl<uint8_t> &Out, bool Copy,
                        uint64_t Label) {
  if (Label < 32) {
    Out.push_back(uint8_t((Copy ? 0xa0 : 0x80) | Label));
    return;
  }
  Out.push_back(Copy ? 0xf8 : 0xf0);
  appendULEB(Out, Label);
}

std::string UnwindProc::encode(uint64_t EndSlot, bool HasPersonality,
                               SmallVectorImpl<uint8_t> &Out) {
  // The events at the end of the procedure have no instruction after them.
  resolve(UINT64_MAX, EndSlot, EndSlot);

  SmallVector<uint8_t, 64> Desc;
  size_t I = 0;
  // Events before the first region are not in a region.
  while (I != Events.size() && Events[I].Kind != EventKind::Prologue &&
         Events[I].Kind != EventKind::Body)
    ++I;
  if (I != 0)
    return "an unwind directive comes before .prologue or .body";

  while (I != Events.size()) {
    bool IsBody = Events[I].Kind == EventKind::Body;
    uint64_t Start = Events[I].Time;
    size_t First = ++I;
    while (I != Events.size() && Events[I].Kind != EventKind::Prologue &&
           Events[I].Kind != EventKind::Body)
      ++I;
    uint64_t End = I == Events.size() ? EndSlot : Events[I].Time;
    uint64_t RLen = End - Start;

    // The region header: R1 if the length fits in 5 bits, else R3.
    if (RLen < 32) {
      Desc.push_back(uint8_t((IsBody ? 0x20 : 0x00) | RLen));
    } else {
      Desc.push_back(IsBody ? 0x61 : 0x60);
      appendULEB(Desc, RLen);
    }

    for (const Event &E : ArrayRef<Event>(Events).slice(First, I - First)) {
      uint64_t T = E.Time - Start;
      switch (E.Kind) {
      case EventKind::Prologue:
      case EventKind::Body:
        llvm_unreachable("a region event ends the loop");
      case EventKind::Save: {
        if (IsBody)
          return ".save must be in a prologue region";
        if (E.Value > 127)
          return ".save needs a general register";
        // P7 <reg>_when, then P3 <reg>_gr.
        Desc.push_back(uint8_t(0xe0 | unsigned(E.Saved)));
        appendULEB(Desc, T);
        unsigned R = getGRSaveCode(E.Saved);
        Desc.push_back(uint8_t(0xb0 | (R >> 1)));
        Desc.push_back(uint8_t(((R & 1) << 7) | E.Value));
        break;
      }
      case EventKind::FFrame:
        if (IsBody)
          return ".fframe must be in a prologue region";
        if (E.Value % 16)
          return "the .fframe size must be a multiple of 16";
        // P7 mem_stack_f: the time and the size in 16-byte units.
        Desc.push_back(0xe0);
        appendULEB(Desc, T);
        appendULEB(Desc, E.Value / 16);
        break;
      case EventKind::Restore: {
        if (!IsBody)
          return ".restore must be in a body region";
        // The time of an epilogue counts back from the last slot.
        if (E.Time >= End)
          return ".restore needs an instruction after it in its region";
        uint64_t Back = End - 1 - E.Time;
        if (E.Value < 32) {
          // B2 epilogue.
          Desc.push_back(uint8_t(0xc0 | E.Value));
          appendULEB(Desc, Back);
        } else {
          // B3 epilogue.
          Desc.push_back(0xe0);
          appendULEB(Desc, Back);
          appendULEB(Desc, E.Value);
        }
        break;
      }
      case EventKind::LabelState:
      case EventKind::CopyState:
        if (!IsBody)
          return ".label_state and .copy_state must be in a body region";
        appendLabel(Desc, E.Kind == EventKind::CopyState, E.Value);
        break;
      case EventKind::VFrame:
        if (IsBody)
          return ".vframe must be in a prologue region";
        if (E.Value > 127)
          return ".vframe needs a general register";
        // P7 mem_stack_v, then P3 psp_gr, as GNU as writes them.
        Desc.push_back(0xe1);
        appendULEB(Desc, T);
        Desc.push_back(0xb0);
        Desc.push_back(uint8_t(E.Value));
        break;
      case EventKind::Spill: {
        // X1 spill_sprel or spill_psprel of r4 to r7 (abreg 0 to 3). The
        // offset field counts 4-byte words: sp + 4 * off, or
        // psp + 16 - 4 * off (".spillpsp r, n" is at psp - n).
        if (E.Value < 4 || E.Value > 7)
          return ".spillsp and .spillpsp support r4 to r7 only";
        int64_t Field = E.PSPRel ? E.Offset + 16 : E.Offset;
        if (Field < 0 || Field % 4)
          return "the spill offset must be a positive multiple of 4";
        Desc.push_back(0xf9);
        Desc.push_back(uint8_t((E.PSPRel ? 0x00 : 0x80) | E.Value));
        appendULEB(Desc, T);
        appendULEB(Desc, uint64_t(Field / 4));
        break;
      }
      }
    }
  }

  // The header: version 1, the E and U handler flags if a personality
  // routine follows, the length in 8-byte words.
  uint64_t Words = alignTo(Desc.size(), 8) / 8;
  uint64_t Header = (uint64_t(1) << 48) | Words;
  if (HasPersonality)
    Header |= uint64_t(3) << 32;
  for (unsigned B = 0; B != 8; ++B)
    Out.push_back(uint8_t(Header >> (8 * B)));
  Out.append(Desc.begin(), Desc.end());
  Out.resize(Out.size() + (Words * 8 - Desc.size()), 0);
  return std::string();
}
