//===-- IA64Bundle.h - IA-64 bundle and slot encoding -----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// IA-64 code is a sequence of 128-bit bundles. A bundle holds a 5-bit template
// in bits 0-4 and three 41-bit instruction slots in bits 5-45, 46-86 and
// 87-127 (little-endian). The template gives the execution unit of each slot
// and the stops. This file has the units and templates that the code emitter,
// the object streamer, the asm backend and the code generator share, and the
// bundle packer. The packer is here so that the code generator can count the
// bundles of an instruction order as the streamer makes them. The slot
// accessors and the encoders of the relocated fields are in
// llvm/BinaryFormat/IA64.h, because the linker uses them too.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64BUNDLE_H
#define LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64BUNDLE_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/bit.h"
#include "llvm/BinaryFormat/IA64.h"
#include <cstdint>

namespace llvm {
namespace IA64 {

/// The execution unit that an instruction needs. An A-unit (integer ALU)
/// instruction can go in an M or an I slot. An L+X instruction (movl, brl)
/// fills slots 1 and 2 of an MLX bundle.
/// UnitAny (break) goes in any slot but L+X; UnitMIF (nop) goes in an M, I
/// or F slot. UnitMI (chk.s with a general register) goes in an M or I
/// slot: its slot is the I-unit encoding, and the bundle sets the M-unit
/// opcode bit (MUnitBit) in an M slot. The assembly parser makes these three
/// for the forms of break, nop, hint and chk.s with no unit.
enum UnitKind : uint8_t {
  UnitA,
  UnitI,
  UnitM,
  UnitF,
  UnitB,
  UnitLX,
  UnitAny,
  UnitMIF,
  UnitMI
};

/// The bit that changes the I-unit encoding of a UnitMI instruction into its
/// M-unit encoding (major opcode 0 to 1).
constexpr uint64_t MUnitBit = uint64_t(1) << 37;

/// A bundle template: the unit of each slot and the stops. Bit K of Stops is
/// a stop after slot K. In an MLX bundle, slot 1 is UnitLX and holds the L
/// and X parts of one instruction.
struct BundleTemplate {
  uint8_t Code;
  UnitKind Slots[3];
  uint8_t Stops;
};

/// What an instruction needs from its slot.
struct SlotNeed {
  /// The execution unit.
  UnitKind Unit = UnitA;
  /// True for a call: the bundle ends after it, because the call returns to
  /// the next bundle.
  bool IsBranch = false;
  /// True for a loop branch (br.cloop, br.ctop, br.cexit, br.wtop,
  /// br.wexit): it is only allowed in slot 2 of a bundle.
  bool LastSlot = false;
};

/// Get the slot need of an instruction with opcode \p Opc. \p Dst and \p Src
/// are the two registers of a register move (MOV), which can use different
/// units; for other opcodes they are not used. Return false if the encoder
/// does not know the opcode.
bool getSlotNeed(unsigned Opc, unsigned Dst, unsigned Src, SlotNeed &Out);

/// All the bundle templates that the packer uses.
ArrayRef<BundleTemplate> getTemplates();

/// Return the template with the slots of \p T and a stop at its end.
const BundleTemplate &withEndStop(const BundleTemplate &T);

/// True if an instruction of unit \p Inst can go in a slot of unit \p Slot.
inline bool fits(UnitKind Inst, UnitKind Slot) {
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
struct BundleFill {
  /// The number of queue entries that the bundle takes.
  unsigned Count = 0;
  /// For each slot, the index of its instruction in the queue, or -1 for a
  /// nop. For MLX, slot 1 has the instruction and slot 2 is -1.
  int Assign[3] = {-1, -1, -1};
};

/// Fill one bundle that starts with queue entry \p First by template \p T.
/// An instruction goes in the next slot whose unit it can use; the slots that
/// it skips get nops. A stop after an instruction must be on a template stop
/// before the next instruction. Count is 0 if the template cannot keep the
/// stops of the instructions. ItemT gives need() (a SlotNeed) and StopAfter.
template <typename ItemT>
BundleFill fillBundle(ArrayRef<ItemT> Queue, size_t First,
                      const BundleTemplate &T) {
  BundleFill F;
  size_t Pos = First;
  // A stop is due before the next instruction.
  bool StopDue = false;
  bool Ended = false;
  for (unsigned Slot = 0; Slot != 3; ++Slot) {
    UnitKind U = T.Slots[Slot];
    if (U == UnitLX) {
      // Slots 1 and 2 of MLX: an L+X instruction, else this template is
      // not usable here (there is no nop.x in the packer).
      if (Ended || Pos == Queue.size() || StopDue ||
          Queue[Pos].need().Unit != UnitLX)
        return BundleFill();
      F.Assign[1] = int(Pos);
      StopDue = Queue[Pos].StopAfter;
      ++Pos;
      if (T.Stops & 4)
        StopDue = false;
      break;
    }
    // A loop branch goes only in slot 2; the slots before it get nops.
    if (!Ended && !StopDue && Pos != Queue.size()) {
      const SlotNeed &N = Queue[Pos].need();
      if (fits(N.Unit, U) && (Slot == 2 || !N.LastSlot)) {
        F.Assign[Slot] = int(Pos);
        StopDue = Queue[Pos].StopAfter;
        Ended = N.IsBranch;
        ++Pos;
      }
    }
    if (T.Stops & (1u << Slot))
      StopDue = false;
  }
  if (StopDue)
    return BundleFill();
  F.Count = unsigned(Pos - First);
  return F;
}

/// Choose the template for the bundle that starts with queue entry \p First:
/// the one that holds the most instructions, then the one with the fewest
/// stops (for larger groups). Return null if no template fits.
template <typename ItemT>
const BundleTemplate *chooseBundle(ArrayRef<ItemT> Queue, size_t First,
                                   BundleFill &Best) {
  const BundleTemplate *BestT = nullptr;
  for (const BundleTemplate &T : getTemplates()) {
    BundleFill F = fillBundle(Queue, First, T);
    if (F.Count == 0)
      continue;
    if (!BestT || F.Count > Best.Count ||
        (F.Count == Best.Count &&
         llvm::popcount(T.Stops) < llvm::popcount(BestT->Stops))) {
      BestT = &T;
      Best = F;
    }
  }
  return BestT;
}

/// Return the number of bundles that the packer makes for \p Queue, or ~0u if
/// no template fits at some point.
template <typename ItemT> unsigned countBundles(ArrayRef<ItemT> Queue) {
  unsigned Bundles = 0;
  for (size_t Pos = 0; Pos != Queue.size(); ++Bundles) {
    BundleFill F;
    if (!chooseBundle(Queue, Pos, F))
      return ~0u;
    Pos += F.Count;
  }
  return Bundles;
}

/// The slot encoding of nop.m, nop.i and nop.f (immediate 0).
constexpr uint64_t NopMIF = 0x00008000000ULL;
/// The slot encoding of nop.b (immediate 0).
constexpr uint64_t NopB = 0x04000000000ULL;

/// imm8 of formats A3 and A8 (sub and cmp with an immediate).
inline uint64_t encodeImm8(int64_t V) {
  return field(V, 13, 7) | field(V >> 7, 36, 1);
}

} // namespace IA64
} // namespace llvm

#endif // LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64BUNDLE_H
