//===-- IA64AsmTable.cpp - IA-64 assembler instruction table --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The table is built at its first use: each operand string of
// IA64AsmTable.def becomes a list of field kinds, and a map gives the forms
// of each mnemonic.
//
//===----------------------------------------------------------------------===//

#include "IA64AsmTable.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/MathExtras.h"
#include <deque>

using namespace llvm;
using namespace llvm::IA64;

namespace {

struct RawEntry {
  const char *Mnemonic;
  const char *Operands;
  UnitKind Unit;
  uint64_t Base;
};

// The unit letters of IA64AsmTable.def.
constexpr UnitKind A = UnitA, I = UnitI, M = UnitM, F = UnitF, B = UnitB,
                   L = UnitLX, N = UnitAny, MIF = UnitMIF, MI = UnitMI;

const RawEntry RawTable[] = {
#define IA64_ASM(MN, OPS, UNIT, BASE) {MN, OPS, UNIT, BASE},
#include "IA64AsmTable.def"
};

/// The kind of the operand name \p S of IA64AsmTable.def.
AsmOpKind parseKind(StringRef S) {
  if (S.ends_with("[r3]"))
    return AsmOpKind::Ind3;
  return StringSwitch<AsmOpKind>(S)
      .Case("r1", AsmOpKind::R1)
      .Case("r2", AsmOpKind::R2)
      .Case("r3", AsmOpKind::R3)
      .Case("r3a", AsmOpKind::R3a)
      .Case("f1", AsmOpKind::F1)
      .Case("f2", AsmOpKind::F2)
      .Case("f3", AsmOpKind::F3)
      .Case("f4", AsmOpKind::F4)
      .Case("f23", AsmOpKind::F23)
      .Case("p1", AsmOpKind::P1)
      .Case("p2", AsmOpKind::P2)
      .Case("b1", AsmOpKind::B1)
      .Case("b2", AsmOpKind::B2)
      .Case("m3", AsmOpKind::M3)
      .Case("arM", AsmOpKind::ArM)
      .Case("arI", AsmOpKind::ArI)
      .Case("cr3", AsmOpKind::Cr3)
      .Case("i8", AsmOpKind::I8)
      .Case("i8m1", AsmOpKind::I8m1)
      .Case("i14", AsmOpKind::I14)
      .Case("i22", AsmOpKind::I22)
      .Case("i64", AsmOpKind::I64)
      .Case("i9a", AsmOpKind::I9a)
      .Case("i9b", AsmOpKind::I9b)
      .Case("cnt2", AsmOpKind::Cnt2)
      .Case("i21", AsmOpKind::I21)
      .Case("mask17", AsmOpKind::Mask17)
      .Case("i44", AsmOpKind::I44)
      .Case("pos6", AsmOpKind::Pos6)
      .Case("len6", AsmOpKind::Len6)
      .Case("cpos6b", AsmOpKind::Cpos6b)
      .Case("cpos6c", AsmOpKind::Cpos6c)
      .Case("cpos6d", AsmOpKind::Cpos6d)
      .Case("len4", AsmOpKind::Len4)
      .Case("i1", AsmOpKind::I1)
      .Case("cnt6", AsmOpKind::Cnt6)
      .Case("shl", AsmOpKind::Shl)
      .Case("shr", AsmOpKind::Shr)
      .Case("inc3", AsmOpKind::Inc3)
      .Case("amask7", AsmOpKind::Amask7)
      .Case("omask7", AsmOpKind::Omask7)
      .Case("fc9", AsmOpKind::Fc9)
      .Case("i24", AsmOpKind::I24)
      .Case("tgt21", AsmOpKind::Tgt21)
      .Case("tgt60", AsmOpKind::Tgt60)
      .Case("tgt21m", AsmOpKind::Tgt21m)
      .Case("tgt21f", AsmOpKind::Tgt21f)
      .Case("i2", AsmOpKind::I2)
      .Case("imm5t", AsmOpKind::Imm5t)
      .Case("cnt5", AsmOpKind::Cnt5)
      .Case("ccnt5", AsmOpKind::Ccnt5)
      .Case("cnt2a", AsmOpKind::Cnt2a)
      .Case("cnt2m", AsmOpKind::Cnt2m)
      .Case("mht8", AsmOpKind::Mht8)
      .Case("i19", AsmOpKind::I19)
      .Case("i62", AsmOpKind::I62)
      .Default(AsmOpKind::Literal);
}

/// Add the operands of the comma-separated list \p List to \p Insn.
void addOperands(AsmInsn &Insn, StringRef List) {
  SmallVector<StringRef, 6> Parts;
  List.split(Parts, ',', -1, /*KeepEmpty=*/false);
  for (StringRef P : Parts) {
    P = P.trim();
    Insn.Ops.push_back({parseKind(P), P});
  }
}

/// The forms of all mnemonics. A deque keeps the addresses of the forms.
struct Table {
  std::deque<AsmInsn> Insns;
  StringMap<SmallVector<const AsmInsn *, 4>> ByName;

  Table() {
    for (const RawEntry &E : RawTable) {
      AsmInsn &Insn = Insns.emplace_back();
      Insn.Mnemonic = E.Mnemonic;
      Insn.Unit = E.Unit;
      Insn.Base = E.Base;
      auto [Defs, Uses] = StringRef(E.Operands).split('=');
      if (StringRef(E.Operands).contains('=')) {
        addOperands(Insn, Defs);
        Insn.NumDefs = Insn.Ops.size();
        addOperands(Insn, Uses);
      } else {
        addOperands(Insn, Defs);
      }
      ByName[Insn.Mnemonic].push_back(&Insn);
    }
  }
};

/// Put \p V into the \p W bits of a slot that start at bit \p Lo.
uint64_t fld(int64_t V, unsigned Lo, unsigned W) {
  return field(uint64_t(V), Lo, W);
}

} // end anonymous namespace

ArrayRef<const AsmInsn *> IA64::lookupAsmInsns(StringRef Mnemonic) {
  static const Table T;
  auto It = T.ByName.find(Mnemonic);
  if (It == T.ByName.end())
    return {};
  return It->second;
}

bool IA64::isAsmRegKind(AsmOpKind Kind) {
  switch (Kind) {
  case AsmOpKind::R1:
  case AsmOpKind::R2:
  case AsmOpKind::R3:
  case AsmOpKind::R3a:
  case AsmOpKind::F1:
  case AsmOpKind::F2:
  case AsmOpKind::F3:
  case AsmOpKind::F4:
  case AsmOpKind::F23:
  case AsmOpKind::P1:
  case AsmOpKind::P2:
  case AsmOpKind::B1:
  case AsmOpKind::B2:
  case AsmOpKind::M3:
  case AsmOpKind::ArM:
  case AsmOpKind::ArI:
  case AsmOpKind::Cr3:
    return true;
  default:
    return false;
  }
}

uint64_t IA64::encodeAsmReg(AsmOpKind Kind, unsigned N) {
  switch (Kind) {
  case AsmOpKind::R1:
  case AsmOpKind::F1:
    return fld(N, 6, 7);
  case AsmOpKind::R2:
  case AsmOpKind::F2:
    return fld(N, 13, 7);
  case AsmOpKind::R3:
  case AsmOpKind::F3:
  case AsmOpKind::M3:
  case AsmOpKind::ArM:
  case AsmOpKind::ArI:
  case AsmOpKind::Cr3:
    return fld(N, 20, 7);
  case AsmOpKind::R3a:
    return fld(N, 20, 2);
  case AsmOpKind::F4:
    return fld(N, 27, 7);
  case AsmOpKind::F23:
    return fld(N, 13, 7) | fld(N, 20, 7);
  case AsmOpKind::P1:
    return fld(N, 6, 6);
  case AsmOpKind::P2:
    return fld(N, 27, 6);
  case AsmOpKind::B1:
    return fld(N, 6, 3);
  case AsmOpKind::B2:
    return fld(N, 13, 3);
  default:
    llvm_unreachable("not a register field");
  }
}

bool IA64::encodeAsmImm(AsmOpKind Kind, int64_t V, uint64_t &Bits) {
  switch (Kind) {
  case AsmOpKind::I8:
    if (!isInt<8>(V))
      return false;
    Bits = encodeImm8(V);
    return true;
  case AsmOpKind::I8m1:
    if (!isInt<8>(V - 1))
      return false;
    Bits = encodeImm8(V - 1);
    return true;
  case AsmOpKind::I14:
    if (!isInt<14>(V))
      return false;
    Bits = encodeImm14(V);
    return true;
  case AsmOpKind::I22:
    if (!isInt<22>(V))
      return false;
    Bits = encodeImm22(V);
    return true;
  case AsmOpKind::I9a:
    if (!isInt<9>(V))
      return false;
    Bits = fld(V, 13, 7) | fld(V >> 7, 27, 1) | fld(V >> 8, 36, 1);
    return true;
  case AsmOpKind::I9b:
    if (!isInt<9>(V))
      return false;
    Bits = fld(V, 6, 7) | fld(V >> 7, 27, 1) | fld(V >> 8, 36, 1);
    return true;
  case AsmOpKind::Cnt2:
    if (V < 1 || V > 4)
      return false;
    Bits = fld(V - 1, 27, 2);
    return true;
  case AsmOpKind::I21:
    if (!isUInt<21>(V))
      return false;
    Bits = fld(V, 6, 20) | fld(V >> 20, 36, 1);
    return true;
  case AsmOpKind::Mask17:
    if (!isInt<17>(V) && !isUInt<17>(V))
      return false;
    Bits = fld(V >> 1, 6, 7) | fld(V >> 8, 24, 8) | fld(V >> 16, 36, 1);
    return true;
  case AsmOpKind::I44:
    if ((V & 0xffff) || !isInt<44>(V))
      return false;
    Bits = fld(V >> 16, 6, 27) | fld(V >> 43, 36, 1);
    return true;
  case AsmOpKind::Pos6:
  case AsmOpKind::Cnt6:
    if (!isUInt<6>(V))
      return false;
    Bits = Kind == AsmOpKind::Pos6 ? fld(V, 14, 6) : fld(V, 27, 6);
    return true;
  case AsmOpKind::Len6:
    if (V < 1 || V > 64)
      return false;
    Bits = fld(V - 1, 27, 6);
    return true;
  case AsmOpKind::Cpos6b:
  case AsmOpKind::Cpos6c:
  case AsmOpKind::Cpos6d:
    if (!isUInt<6>(V))
      return false;
    Bits = fld(63 - V,
               Kind == AsmOpKind::Cpos6b   ? 14
               : Kind == AsmOpKind::Cpos6c ? 20
                                           : 31,
               6);
    return true;
  case AsmOpKind::Len4:
    if (V < 1 || V > 16)
      return false;
    Bits = fld(V - 1, 27, 4);
    return true;
  case AsmOpKind::I1:
    if (V != 0 && V != -1)
      return false;
    Bits = fld(V, 36, 1);
    return true;
  case AsmOpKind::Shl:
    if (V < 1 || V > 63)
      return false;
    Bits = fld(63 - V, 20, 6) | fld(63 - V, 27, 6);
    return true;
  case AsmOpKind::Shr:
    if (V < 1 || V > 63)
      return false;
    Bits = fld(V, 14, 6) | fld(63 - V, 27, 6);
    return true;
  case AsmOpKind::Inc3: {
    int64_t Abs = V < 0 ? -V : V;
    unsigned Code;
    switch (Abs) {
    case 16:
      Code = 0;
      break;
    case 8:
      Code = 1;
      break;
    case 4:
      Code = 2;
      break;
    case 1:
      Code = 3;
      break;
    default:
      return false;
    }
    Bits = fld(Code, 13, 2) | fld(V < 0, 15, 1);
    return true;
  }
  case AsmOpKind::Amask7:
  case AsmOpKind::Omask7:
    if (!isUInt<7>(V))
      return false;
    Bits = fld(V, Kind == AsmOpKind::Amask7 ? 13 : 20, 7);
    return true;
  case AsmOpKind::Fc9:
    if (!isUInt<9>(V))
      return false;
    Bits = fld(V, 33, 2) | fld(V >> 2, 20, 7);
    return true;
  case AsmOpKind::I24:
    if (!isUInt<24>(V))
      return false;
    Bits = fld(V, 6, 21) | fld(V >> 21, 31, 2) | fld(V >> 23, 36, 1);
    return true;
  case AsmOpKind::I2:
    if (!isUInt<2>(V))
      return false;
    Bits = fld(V, 13, 2);
    return true;
  case AsmOpKind::Imm5t:
    if (V < 32 || V > 63)
      return false;
    Bits = fld(V - 32, 14, 5);
    return true;
  case AsmOpKind::Cnt5:
  case AsmOpKind::Ccnt5:
    if (!isUInt<5>(V))
      return false;
    Bits = Kind == AsmOpKind::Cnt5 ? fld(V, 14, 5) : fld(31 - V, 20, 5);
    return true;
  case AsmOpKind::Cnt2a:
    if (V < 1 || V > 3)
      return false;
    Bits = fld(V - 1, 27, 2);
    return true;
  case AsmOpKind::Cnt2m: {
    unsigned Code;
    switch (V) {
    case 0:
      Code = 0;
      break;
    case 7:
      Code = 1;
      break;
    case 15:
      Code = 2;
      break;
    case 16:
      Code = 3;
      break;
    default:
      return false;
    }
    Bits = fld(Code, 30, 2);
    return true;
  }
  case AsmOpKind::Mht8:
    if (!isUInt<8>(V))
      return false;
    Bits = fld(V, 20, 8);
    return true;
  case AsmOpKind::I19:
    if (!isUInt<19>(V))
      return false;
    Bits = fld(V, 6, 20);
    return true;
  default:
    return false;
  }
}
