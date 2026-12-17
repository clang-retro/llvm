//===-- IA64AsmTable.h - IA-64 assembler instruction table ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The table of the IA-64 assembly language (IA64AsmTable.def) and the
// encoders of its operand fields. The assembly parser finds the forms of a
// mnemonic here, selects the form that the operands match and encodes the
// slot.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64ASMTABLE_H
#define LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64ASMTABLE_H

#include "IA64Bundle.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include <cstdint>

namespace llvm {
namespace IA64 {

/// The field of an operand. The comment gives the bits and the value range.
enum class AsmOpKind : uint8_t {
  R1,     // General register, bits 6-12.
  R2,     // General register, bits 13-19.
  R3,     // General register, bits 20-26.
  R3a,    // General register r0-r3, bits 20-21 (addl).
  F1,     // FP register, bits 6-12.
  F2,     // FP register, bits 13-19.
  F3,     // FP register, bits 20-26.
  F4,     // FP register, bits 27-33.
  F23,    // FP register in bits 13-19 and 20-26.
  P1,     // Predicate register, bits 6-11.
  P2,     // Predicate register, bits 27-32.
  B1,     // Branch register, bits 6-8.
  B2,     // Branch register, bits 13-15.
  M3,     // [general register], bits 20-26.
  ArM,    // Application register 0-63 (M unit), bits 20-26.
  ArI,    // Application register 64-127 (I unit), bits 20-26.
  Cr3,    // Control register, bits 20-26.
  I8,     // Signed 8 bits: 13-19, sign 36.
  I8m1,   // Signed 8 bits of value - 1 (cmp.gt and cmp.le with an immediate).
  I14,    // Signed 14 bits (adds), or an expression.
  I22,    // Signed 22 bits (addl), or an expression.
  I64,    // 64 bits (movl), or an expression.
  I9a,    // Signed 9 bits: 13-19, 27, sign 36 (load post-increment).
  I9b,    // Signed 9 bits: 6-12, 27, sign 36 (store post-increment).
  Cnt2,   // 1-4, as value - 1 in bits 27-28 (shladd).
  I21,    // Unsigned 21 bits: 6-25, 36 (break, nop).
  Mask17, // Predicate mask: bits 1-15 in 6-12 and 24-31, sign 36.
  I44,    // Rotating predicates: value >> 16 in 6-32, sign 36.
  Pos6,   // 0-63, bits 14-19.
  Len6,   // 1-64, as value - 1 in bits 27-32.
  Cpos6b, // 0-63, as 63 - value in bits 14-19.
  Cpos6c, // 0-63, as 63 - value in bits 20-25.
  Cpos6d, // 0-63, as 63 - value in bits 31-36.
  Len4,   // 1-16, as value - 1 in bits 27-30.
  I1,     // 0 or -1, bit 36.
  Cnt6,   // 0-63, bits 27-32.
  Shl,    // shl count n: 63 - n in bits 20-25 and 27-32.
  Shr,    // shr count n: n in bits 14-19, 63 - n in bits 27-32.
  Inc3,   // fetchadd increment: +-1, 4, 8, 16 in bits 13-15.
  Amask7, // 7 bits, 13-19.
  Omask7, // 7 bits, 20-26.
  Fc9,    // fclass: bits 0-1 in 33-34, bits 2-8 in 20-26.
  I24,    // 24 bits: 6-26, 31-32, 36.
  Tgt21,  // IP-relative target, 21 bits (B1, B3).
  Tgt60,  // IP-relative target, 60 bits (X3, X4).
  Tgt21m, // IP-relative target of chk.s: 6-12, 20-32, sign 36 (I20, M20, M21).
  Tgt21f, // IP-relative target of fchkf: 6-25, sign 36 (F14).
  I2,     // 0-3, bits 13-14 (probe).
  Imm5t,  // 32-63, as value - 32 in bits 14-18 (tf).
  Cnt5,   // 0-31, bits 14-18 (pshr).
  Ccnt5,  // 0-31, as 31 - value in bits 20-24 (pshl).
  Cnt2a,  // 1-3, as value - 1 in bits 27-28 (pshladd2, pshradd2).
  Cnt2m,  // 0, 7, 15 or 16, as 0-3 in bits 30-31 (pmpyshr2).
  Mht8,   // 8 bits, 20-27 (mux2).
  I19,    // Unsigned 19 bits: 6-25, 36 (hint).
  I62,    // 62 bits: 6-25 and 36 of the X slot, the rest in the L slot.
  Ind3,   // Indirect register file entry, such as rr[r3]: r3 in bits 20-26.
  Literal // A fixed name, such as ar.ccv or pr.
};

/// One operand of a form.
struct AsmOperandSpec {
  AsmOpKind Kind;
  /// The name, for a Literal.
  StringRef Name;
};

/// One form of a mnemonic.
struct AsmInsn {
  StringRef Mnemonic;
  UnitKind Unit;
  uint64_t Base;
  /// The number of operands before '='.
  unsigned NumDefs = 0;
  SmallVector<AsmOperandSpec, 6> Ops;
};

/// Return the forms of \p Mnemonic in table order, or an empty list.
ArrayRef<const AsmInsn *> lookupAsmInsns(StringRef Mnemonic);

/// Encode the constant \p V into the field of \p Kind. Return false if the
/// value is out of range for the field. The register and expression kinds
/// are not encoded here.
bool encodeAsmImm(AsmOpKind Kind, int64_t V, uint64_t &Bits);

/// True if \p Kind takes a register number.
bool isAsmRegKind(AsmOpKind Kind);

/// Encode register number \p N into the field of \p Kind.
uint64_t encodeAsmReg(AsmOpKind Kind, unsigned N);

} // namespace IA64
} // namespace llvm

#endif // LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64ASMTABLE_H
