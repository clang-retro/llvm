//===-- SuperHDSPCodec.h - SH-DSP parallel instructions ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The SH-DSP has two instruction forms that hold more than one operation:
//
// - The double data transfer (16 bits, 1111 00aa aaaa aaaa): a movx part
//   and a movy part, for example "movx.w @r4+,x0 movy.w @r6+,y0".
// - The parallel instruction (32 bits, 1111 10aa aaaa aaaa bbbb ...): a
//   double data transfer in the first word and a DSP operation in the second
//   word, for example "padd x0,y0,a0 pmuls x1,y1,m0 movx.w @r4+,x0".
//
// The assembler, the disassembler and the printer use this file to change
// between the text and the bits. The MCInst of each form has one immediate
// operand: the 10 bits "a" of the double data transfer, or the 26 bits "a"
// and "b" of the parallel instruction.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHDSPCODEC_H
#define LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHDSPCODEC_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include <cstdint>
#include <string>

namespace llvm {
namespace SuperHDSP {

/// The registers of the DSP unit and the other names that the parallel
/// instructions use. The values of A1 to A0G are the 4-bit register numbers
/// of the destination fields.
enum Reg : uint8_t {
  NoReg = 0,
  A1 = 5,
  A0 = 7,
  X0 = 8,
  X1 = 9,
  Y0 = 10,
  Y1 = 11,
  M0 = 12,
  A1G = 13,
  M1 = 14,
  A0G = 15,
  MACH = 16,
  MACL = 17,
};

/// Returns the register for a name (lower case), or NoReg.
Reg parseRegName(StringRef Name);

/// Returns the name of a register.
StringRef getRegName(Reg R);

/// An operand of a part of a parallel instruction.
struct Operand {
  enum KindTy : uint8_t { DSPReg, Imm, Mem } Kind = DSPReg;
  /// The memory forms: @rn, @rn+ and @rn+ix (ix is r8 or r9).
  enum MemMode : uint8_t { Ind = 1, Inc = 2, IncIdx = 3 };
  Reg R = NoReg;
  int64_t ImmVal = 0;
  unsigned Base = 0;  // The address register number (0 to 15).
  unsigned Index = 0; // The index register number (8 or 9) of IncIdx.
  MemMode Mode = Ind;
};

/// A part of a parallel instruction: a mnemonic and its operands.
struct Part {
  std::string Name;
  SmallVector<Operand, 3> Ops;
};

/// Returns true if Name is the mnemonic of a part of a parallel
/// instruction (for example nopx, movx.w, padd, pmuls, dct).
bool isPartName(StringRef Name);

/// Returns the number of operands of the part Name, as the assembler reads
/// them: 0 for nopx, nopy, dct and dcf, else -1 (one or more operands).
int getFixedOperandCount(StringRef Name);

/// The result of encode.
struct Encoding {
  bool Is32 = false;  // The parallel instruction (32 bits).
  uint32_t Value = 0; // The 10 or 26 bits of the operand.
};

/// Changes the parts of one statement into bits. SH4AL is true for the
/// SH4AL-DSP. Returns false and sets Error if the parts are not valid.
bool encode(ArrayRef<Part> Parts, bool SH4AL, Encoding &Out,
            std::string &Error);

/// Writes the text of a double data transfer (the 10 bits "a"). Returns
/// false if the bits are not a valid instruction.
bool printDDT(uint32_t A, bool SH4AL, std::string &Out);

/// Writes the text of a parallel instruction (26 bits: "a" in bits 25-16
/// and "b" in bits 15-0). Returns false if the bits are not valid.
bool printPPI(uint32_t AB, bool SH4AL, std::string &Out);

} // namespace SuperHDSP
} // namespace llvm

#endif
