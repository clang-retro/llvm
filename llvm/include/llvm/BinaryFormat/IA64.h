//===-- llvm/BinaryFormat/IA64.h - IA-64 instruction fields -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// IA-64 code is a sequence of 16-byte bundles. A bundle has a 5-bit template
// in bits 0-4 and three 41-bit instruction slots in bits 5-45, 46-86 and
// 87-127 (little-endian). This file has the slot accessors and the encoders
// of the immediate fields that relocations change. The fields are not
// contiguous in the slot. The assembler (its fixups) and the linker (its
// relocations) use the same encoders.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_BINARYFORMAT_IA64_H
#define LLVM_BINARYFORMAT_IA64_H

#include <cstdint>

namespace llvm {
namespace IA64 {

/// The bits of one slot.
constexpr uint64_t SlotMask = (uint64_t(1) << 41) - 1;

/// Put \p Value into the \p Width bits of a slot that start at bit \p Lo.
inline uint64_t field(uint64_t Value, unsigned Lo, unsigned Width) {
  return (Value & ((uint64_t(1) << Width) - 1)) << Lo;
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

/// imm21 of format F14 (chk.s.f): a displacement in bundles.
inline uint64_t encodeTarget21F(int64_t Bundles) {
  return field(Bundles, 6, 20) | field(Bundles >> 20, 36, 1);
}

/// imm21 of formats M20 to M22 (chk.s.m, chk.a): a displacement in bundles.
inline uint64_t encodeTarget21M(int64_t Bundles) {
  return field(Bundles, 6, 7) | field(Bundles >> 7, 20, 13) |
         field(Bundles >> 20, 36, 1);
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

/// Read the two little-endian 64-bit halves of the bundle at \p Bundle.
inline void readBundle(const uint8_t *Bundle, uint64_t &Lo, uint64_t &Hi) {
  Lo = Hi = 0;
  for (unsigned I = 0; I != 8; ++I) {
    Lo |= uint64_t(Bundle[I]) << (8 * I);
    Hi |= uint64_t(Bundle[8 + I]) << (8 * I);
  }
}

/// Write the two little-endian 64-bit halves of the bundle at \p Bundle.
inline void writeBundle(uint8_t *Bundle, uint64_t Lo, uint64_t Hi) {
  for (unsigned I = 0; I != 8; ++I) {
    Bundle[I] = uint8_t(Lo >> (8 * I));
    Bundle[8 + I] = uint8_t(Hi >> (8 * I));
  }
}

/// Read slot \p Slot of the 16-byte bundle at \p Bundle.
inline uint64_t getSlot(const uint8_t *Bundle, unsigned Slot) {
  uint64_t Lo, Hi;
  readBundle(Bundle, Lo, Hi);
  switch (Slot) {
  case 0:
    return (Lo >> 5) & SlotMask;
  case 1:
    return ((Lo >> 46) | (Hi << 18)) & SlotMask;
  default:
    return (Hi >> 23) & SlotMask;
  }
}

/// Write slot \p Slot of the 16-byte bundle at \p Bundle.
inline void setSlot(uint8_t *Bundle, unsigned Slot, uint64_t V) {
  uint64_t Lo, Hi;
  readBundle(Bundle, Lo, Hi);
  V &= SlotMask;
  switch (Slot) {
  case 0:
    Lo = (Lo & ~(SlotMask << 5)) | (V << 5);
    break;
  case 1:
    // Bits 0-17 of the slot are bits 46-63 of Lo; bits 18-40 are bits 0-22
    // of Hi.
    Lo = (Lo & ((uint64_t(1) << 46) - 1)) | (V << 46);
    Hi = (Hi & ~((uint64_t(1) << 23) - 1)) | (V >> 18);
    break;
  default:
    Hi = (Hi & ((uint64_t(1) << 23) - 1)) | (V << 23);
    break;
  }
  writeBundle(Bundle, Lo, Hi);
}

/// OR \p Bits into slot \p Slot of the bundle at \p Bundle.
inline void orSlot(uint8_t *Bundle, unsigned Slot, uint64_t Bits) {
  setSlot(Bundle, Slot, getSlot(Bundle, Slot) | Bits);
}

/// Write a bundle from its template and its three slots.
inline void writeBundle(uint8_t *Bundle, unsigned Template, uint64_t S0,
                        uint64_t S1, uint64_t S2) {
  uint64_t Lo = (Template & 0x1f) | (S0 & SlotMask) << 5 | (S1 << 46);
  uint64_t Hi = (S1 & SlotMask) >> 18 | (S2 & SlotMask) << 23;
  writeBundle(Bundle, Lo, Hi);
}

} // namespace IA64
} // namespace llvm

#endif // LLVM_BINARYFORMAT_IA64_H
