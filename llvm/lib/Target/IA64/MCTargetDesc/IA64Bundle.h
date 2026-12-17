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
// and the stops. This file has the helpers that the code emitter, the object
// streamer and the asm backend share: the slot accessors and the encoders of
// the immediate fields, which are not contiguous in the slot.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64BUNDLE_H
#define LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64BUNDLE_H

#include <cstdint>

namespace llvm {
namespace IA64 {

/// The execution unit that an instruction needs. An A-unit (integer ALU)
/// instruction can go in an M or an I slot. An L+X instruction (movl, brl)
/// fills slots 1 and 2 of an MLX bundle.
/// UnitAny (break) goes in any slot but L+X; UnitMIF (nop) goes in an M, I
/// or F slot. The assembly parser makes these two for the forms of break and
/// nop with no unit.
enum UnitKind : uint8_t {
  UnitA,
  UnitI,
  UnitM,
  UnitF,
  UnitB,
  UnitLX,
  UnitAny,
  UnitMIF
};

/// A bundle template: the unit of each slot and the stops. Bit K of Stops is
/// a stop after slot K. In an MLX bundle, slot 1 is UnitLX and holds the L
/// and X parts of one instruction.
struct BundleTemplate {
  uint8_t Code;
  UnitKind Slots[3];
  uint8_t Stops;
};

constexpr uint64_t SlotMask = (uint64_t(1) << 41) - 1;

/// The slot encoding of nop.m, nop.i and nop.f (immediate 0).
constexpr uint64_t NopMIF = 0x00008000000ULL;
/// The slot encoding of nop.b (immediate 0).
constexpr uint64_t NopB = 0x04000000000ULL;

/// Put \p Value into the \p Width bits of a slot that start at bit \p Lo.
inline uint64_t field(uint64_t Value, unsigned Lo, unsigned Width) {
  return (Value & ((uint64_t(1) << Width) - 1)) << Lo;
}

/// imm8 of formats A3 and A8 (sub and cmp with an immediate).
inline uint64_t encodeImm8(int64_t V) {
  return field(V, 13, 7) | field(V >> 7, 36, 1);
}

/// imm14 of format A4 (adds).
inline uint64_t encodeImm14(int64_t V) {
  return field(V, 13, 7) | field(V >> 7, 27, 6) | field(V >> 13, 36, 1);
}

/// imm22 of format A5 (addl).
inline uint64_t encodeImm22(int64_t V) {
  return field(V, 13, 7) | field(V >> 7, 27, 9) | field(V >> 16, 22, 5) |
         field(V >> 21, 36, 1);
}

/// The X-slot part of imm64 of format X2 (movl).
inline uint64_t encodeImm64X(uint64_t V) {
  return field(V, 13, 7) | field(V >> 7, 27, 9) | field(V >> 16, 22, 5) |
         field(V >> 21, 21, 1) | field(V >> 63, 36, 1);
}

/// The L-slot part of imm64 of format X2 (movl): bits 22-62.
inline uint64_t encodeImm64L(uint64_t V) { return (V >> 22) & SlotMask; }

/// imm21 of formats B1 and B3: a displacement in bundles.
inline uint64_t encodeTarget21(int64_t Bundles) {
  return field(Bundles, 13, 20) | field(Bundles >> 20, 36, 1);
}

/// The X-slot part of imm60 of formats X3 and X4 (brl).
inline uint64_t encodeTarget60X(int64_t Bundles) {
  return field(Bundles, 13, 20) | field(Bundles >> 59, 36, 1);
}

/// The L-slot part of imm60 of formats X3 and X4 (brl): bits 20-58 of the
/// displacement in L-slot bits 2-40.
inline uint64_t encodeTarget60L(int64_t Bundles) {
  return field(Bundles >> 20, 2, 39);
}

/// Read slot \p Slot of the 16-byte bundle at \p Bundle.
inline uint64_t getSlot(const uint8_t *Bundle, unsigned Slot) {
  unsigned Lo = 5 + 41 * Slot;
  uint64_t V = 0;
  for (unsigned Bit = 0; Bit != 41; ++Bit) {
    unsigned B = Lo + Bit;
    V |= uint64_t((Bundle[B / 8] >> (B % 8)) & 1) << Bit;
  }
  return V;
}

/// Write slot \p Slot of the 16-byte bundle at \p Bundle.
inline void setSlot(uint8_t *Bundle, unsigned Slot, uint64_t V) {
  unsigned Lo = 5 + 41 * Slot;
  for (unsigned Bit = 0; Bit != 41; ++Bit) {
    unsigned B = Lo + Bit;
    uint8_t Mask = uint8_t(1u << (B % 8));
    if ((V >> Bit) & 1)
      Bundle[B / 8] |= Mask;
    else
      Bundle[B / 8] &= uint8_t(~Mask);
  }
}

/// Write a bundle from its template and its three slots.
inline void writeBundle(uint8_t *Bundle, unsigned Template, uint64_t S0,
                        uint64_t S1, uint64_t S2) {
  // Bits 0-63 and 64-127 of the 128-bit little-endian value.
  uint64_t Lo = (Template & 0x1f) | (S0 & SlotMask) << 5 | (S1 << 46);
  uint64_t Hi = (S1 & SlotMask) >> 18 | (S2 & SlotMask) << 23;
  for (unsigned I = 0; I != 8; ++I) {
    Bundle[I] = uint8_t(Lo >> (8 * I));
    Bundle[8 + I] = uint8_t(Hi >> (8 * I));
  }
}

} // namespace IA64
} // namespace llvm

#endif // LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64BUNDLE_H
