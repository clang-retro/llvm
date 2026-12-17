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
// the object streamer and the asm backend share. The slot accessors and the
// encoders of the relocated fields are in llvm/BinaryFormat/IA64.h, because
// the linker uses them too.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64BUNDLE_H
#define LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64BUNDLE_H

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
