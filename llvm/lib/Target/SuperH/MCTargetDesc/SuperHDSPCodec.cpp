//===-- SuperHDSPCodec.cpp - SH-DSP parallel instructions -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The bits of the double data transfer ("a", 10 bits):
//
//   bit 9  movx address: r4/r5 (or r0/r1 in a single SH4AL-DSP movx)
//   bit 8  movy address: r6/r7 (or r2/r3)
//   bit 7  movx register
//   bit 6  movy register
//   bit 5  movx direction (1: store)
//   bit 4  movy direction (1: store)
//   bits 3-2  movx address mode: 0 nopx, 1 @r, 2 @r+, 3 @r+r8
//   bits 1-0  movy address mode: 0 nopy, 1 @r, 2 @r+, 3 @r+r9
//
// The SH4AL-DSP adds a movx without a movy, and a movy without a movx, which
// use the bits of the other part for more registers and for the .l size.
//
// The DSP operation ("b", 16 bits) has three groups:
//
//   000s 0iii iiii nnnn  pshl (s = 0) or psha (s = 1) #imm,Dz
//   01.. .... .... ....  pmuls, alone or with padd, psub or pclr
//   other                one operation, with an optional condition (dct or
//                        dcf) in bits 9-8
//
//===----------------------------------------------------------------------===//

#include "SuperHDSPCodec.h"
#include "llvm/ADT/StringSwitch.h"

using namespace llvm;
using namespace llvm::SuperHDSP;

namespace {

/// The operand kinds of the DSP operations.
enum ArgKind : uint8_t {
  ArgEnd,
  ArgX,    // Sx (bits 7-6): x0, x1, a0, a1.
  ArgY,    // Sy (bits 5-4): y0, y1, m0, m1.
  ArgN,    // Dz (bits 3-0): any DSP register.
  ArgMACH, // mach.
  ArgMACL, // macl.
};

/// The classes of the DSP operations. Bits 9-8 of an unconditional
/// operation are 0 (Uncond, UncondIgnY) or 1 (Cond). A Cond operation can
/// have dct (bits 9-8 = 2) or dcf (3).
enum OpClass : uint8_t { Uncond, UncondIgnY, Cond };

/// The extra rule for bits 7-4 of some operations.
enum NibRule : uint8_t {
  AnyNib, // All values.
  YIs0,   // Bits 5-4 are 0.
  YIs1,   // Bits 5-4 are 1.
  XIs0,   // Bits 7-6 are 0.
  XIs1,   // Bits 7-6 are 1.
};

/// A DSP operation of the third group.
struct OpDesc {
  const char *Name;
  OpClass Class;
  uint8_t Hi;  // Bits 15-12.
  uint8_t Mid; // Bits 11-8 (unconditional form).
  NibRule Rule;
  ArgKind Args[3];
  bool SH4ALOnly;
};

/// The DSP operations of the third group. The disassembler uses the first
/// entry that agrees with the bits, so the order is important.
const OpDesc Ops[] = {
    {"psubc", Uncond, 0xA, 0x0, AnyNib, {ArgX, ArgY, ArgN}, false},
    {"paddc", Uncond, 0xB, 0x0, AnyNib, {ArgX, ArgY, ArgN}, false},
    {"pcmp", Uncond, 0x8, 0x4, AnyNib, {ArgX, ArgY, ArgEnd}, false},
    {"pwsb", Uncond, 0xA, 0x4, AnyNib, {ArgX, ArgY, ArgN}, false},
    {"pwad", Uncond, 0xB, 0x4, AnyNib, {ArgX, ArgY, ArgN}, false},
    {"pabs", UncondIgnY, 0x8, 0x8, AnyNib, {ArgX, ArgN, ArgEnd}, false},
    {"pabs", Cond, 0x8, 0x9, YIs1, {ArgX, ArgN, ArgEnd}, true},
    {"pabs", UncondIgnY, 0xA, 0x8, AnyNib, {ArgY, ArgN, ArgEnd}, false},
    {"pabs", Cond, 0xA, 0x9, XIs1, {ArgY, ArgN, ArgEnd}, true},
    {"prnd", UncondIgnY, 0x9, 0x8, AnyNib, {ArgX, ArgN, ArgEnd}, false},
    {"prnd", Cond, 0x9, 0x9, YIs1, {ArgX, ArgN, ArgEnd}, true},
    {"prnd", UncondIgnY, 0xB, 0x8, AnyNib, {ArgY, ArgN, ArgEnd}, false},
    {"prnd", Cond, 0xB, 0x9, XIs1, {ArgY, ArgN, ArgEnd}, true},
    {"pshl", Cond, 0x8, 0x1, AnyNib, {ArgX, ArgY, ArgN}, false},
    {"psha", Cond, 0x9, 0x1, AnyNib, {ArgX, ArgY, ArgN}, false},
    {"psub", Cond, 0xA, 0x1, AnyNib, {ArgX, ArgY, ArgN}, false},
    {"psub", Cond, 0x8, 0x5, AnyNib, {ArgY, ArgX, ArgN}, true},
    {"padd", Cond, 0xB, 0x1, AnyNib, {ArgX, ArgY, ArgN}, false},
    {"pand", Cond, 0x9, 0x5, AnyNib, {ArgX, ArgY, ArgN}, false},
    {"pxor", Cond, 0xA, 0x5, AnyNib, {ArgX, ArgY, ArgN}, false},
    {"por", Cond, 0xB, 0x5, AnyNib, {ArgX, ArgY, ArgN}, false},
    {"pdec", Cond, 0x8, 0x9, AnyNib, {ArgX, ArgN, ArgEnd}, false},
    {"pdec", Cond, 0xA, 0x9, AnyNib, {ArgY, ArgN, ArgEnd}, false},
    {"pinc", Cond, 0x9, 0x9, YIs0, {ArgX, ArgN, ArgEnd}, false},
    {"pinc", Cond, 0xB, 0x9, XIs0, {ArgY, ArgN, ArgEnd}, false},
    {"pclr", Cond, 0x8, 0xD, AnyNib, {ArgN, ArgEnd, ArgEnd}, false},
    {"pdmsb", Cond, 0x9, 0xD, YIs0, {ArgX, ArgN, ArgEnd}, false},
    {"pdmsb", Cond, 0xB, 0xD, XIs0, {ArgY, ArgN, ArgEnd}, false},
    {"pneg", Cond, 0xC, 0x9, AnyNib, {ArgX, ArgN, ArgEnd}, false},
    {"pneg", Cond, 0xE, 0x9, AnyNib, {ArgY, ArgN, ArgEnd}, false},
    {"pcopy", Cond, 0xD, 0x9, AnyNib, {ArgX, ArgN, ArgEnd}, false},
    {"pcopy", Cond, 0xF, 0x9, AnyNib, {ArgY, ArgN, ArgEnd}, false},
    {"psts", Cond, 0xC, 0xD, AnyNib, {ArgMACH, ArgN, ArgEnd}, false},
    {"psts", Cond, 0xD, 0xD, AnyNib, {ArgMACL, ArgN, ArgEnd}, false},
    {"plds", Cond, 0xE, 0xD, AnyNib, {ArgN, ArgMACH, ArgEnd}, false},
    {"plds", Cond, 0xF, 0xD, AnyNib, {ArgN, ArgMACL, ArgEnd}, false},
    {"pswap", Cond, 0x9, 0xD, YIs1, {ArgX, ArgN, ArgEnd}, true},
    {"pswap", Cond, 0xB, 0xD, XIs1, {ArgY, ArgN, ArgEnd}, true},
};

/// The registers of the Sx field, the Sy field, the pmuls Se, Sf and Sg
/// fields, and the Du field of padd, psub and pclr with pmuls.
const Reg SxRegs[4] = {X0, X1, A0, A1};
const Reg SyRegs[4] = {Y0, Y1, M0, M1};
const Reg SeRegs[4] = {X0, X1, Y0, A1};
const Reg SfRegs[4] = {Y0, Y1, X0, A1};
const Reg SgRegs[4] = {M0, M1, A0, A1};
const Reg DuRegs[4] = {X0, Y0, A0, A1};

/// Returns the index of R in the table Regs, or -1.
int indexOf(const Reg (&Regs)[4], Reg R) {
  for (int I = 0; I != 4; ++I)
    if (Regs[I] == R)
      return I;
  return -1;
}

/// Returns true if N is the number of a DSP register in a Dz field.
bool isDzReg(unsigned N) { return N == A1 || N == A0 || (N >= X0 && N <= A0G); }

/// Returns true if bits 7-4 (Nib) agree with the rule.
bool ruleHolds(NibRule Rule, unsigned Nib) {
  switch (Rule) {
  case AnyNib:
    return true;
  case YIs0:
    return (Nib & 3) == 0;
  case YIs1:
    return (Nib & 3) == 1;
  case XIs0:
    return (Nib & 0xC) == 0;
  case XIs1:
    return (Nib & 0xC) == 4;
  }
  return false;
}

/// Returns the bits 7-4 that the rule sets.
unsigned ruleBits(NibRule Rule) {
  return Rule == YIs1 ? 0x10 : Rule == XIs1 ? 0x40 : 0;
}

/// The text of a part: a mnemonic and its operands.
struct PartText {
  std::string Name;
  std::string Ops;
};

/// Joins the parts into the text of one instruction.
std::string joinParts(ArrayRef<PartText> Parts) {
  std::string S;
  for (const PartText &P : Parts) {
    if (!S.empty())
      S += ' ';
    S += P.Name;
    if (!P.Ops.empty()) {
      S += S.size() == P.Name.size() ? '\t' : ' ';
      S += P.Ops;
    }
  }
  return S;
}

/// Returns the text of a memory operand.
std::string memText(unsigned Base, unsigned Mode, unsigned Index) {
  std::string S = "@r" + std::to_string(Base);
  if (Mode >= 2)
    S += '+';
  if (Mode == 3)
    S += "r" + std::to_string(Index);
  return S;
}

/// Adds the text of a move part.
void addMove(SmallVectorImpl<PartText> &Out, const char *Name, bool Store,
             unsigned Base, unsigned Mode, unsigned Index, Reg R) {
  std::string M = memText(Base, Mode, Index);
  std::string RS = getRegName(R).str();
  Out.push_back({Name, Store ? RS + "," + M : M + "," + RS});
}

/// Adds the parts of a double data transfer to Out. Returns false if the
/// bits are not valid.
bool decodeDDT(uint32_t A, bool Is32, bool SH4AL,
               SmallVectorImpl<PartText> &Out) {
  unsigned XMode = (A >> 2) & 3, YMode = A & 3;
  bool YOnlyWide = YMode && !XMode && (A & 0x2A0);
  bool XOnlyWide = XMode && !YMode && (A & 0x150);
  if (YOnlyWide || XOnlyWide) {
    // A single SH4AL-DSP move.
    if (!SH4AL)
      return false;
    unsigned Op = (A >> 4) & 3, RM = (A >> 6) & 3;
    if (YOnlyWide) {
      unsigned Base = ((A & 0x200) ? 2 : 6) + ((A >> 8) & 1);
      bool Store = Op & 1, Long = Op & 2;
      Reg R = Store ? ((RM & 2) ? ((RM & 1) ? Y1 : Y0) : ((RM & 1) ? A1 : A0))
                    : ((RM & 2) ? ((RM & 1) ? X1 : X0) : ((RM & 1) ? Y1 : Y0));
      addMove(Out, Long ? "movy.l" : "movy.w", Store, Base, YMode, 9, R);
    } else {
      unsigned Base = ((A & 0x100) ? 0 : 4) + ((A >> 9) & 1);
      bool Store = Op & 2, Long = Op & 1;
      Reg R = Store ? ((RM & 1) ? ((RM & 2) ? X1 : X0) : ((RM & 2) ? A1 : A0))
                    : ((RM & 1) ? ((RM & 2) ? Y1 : Y0) : ((RM & 2) ? X1 : X0));
      addMove(Out, Long ? "movx.l" : "movx.w", Store, Base, XMode, 8, R);
    }
    return true;
  }
  if (!XMode && !YMode) {
    if (A != 0)
      return false;
    if (!Is32) {
      Out.push_back({"nopx", ""});
      Out.push_back({"nopy", ""});
    }
    return true;
  }
  // A direction bit without an address mode is not valid.
  if ((!XMode && (A & 0x20)) || (!YMode && (A & 0x10)))
    return false;
  if (XMode) {
    bool Store = A & 0x20, R1 = A & 0x80;
    addMove(Out, "movx.w", Store, 4 + ((A >> 9) & 1), XMode, 8,
            Store ? (R1 ? A1 : A0) : (R1 ? X1 : X0));
  }
  if (YMode) {
    bool Store = A & 0x10, R1 = A & 0x40;
    addMove(Out, "movy.w", Store, 6 + ((A >> 8) & 1), YMode, 9,
            Store ? (R1 ? A1 : A0) : (R1 ? Y1 : Y0));
  }
  return true;
}

/// Adds the parts of a DSP operation to Out. Returns false if the bits are
/// not valid.
bool decodeOp(uint32_t B, bool SH4AL, SmallVectorImpl<PartText> &Out) {
  auto Reg2 = [](Reg R) { return getRegName(R).str(); };
  if ((B & 0xE800) == 0) {
    // pshl or psha with an immediate.
    if (!isDzReg(B & 0xF))
      return false;
    Out.push_back(
        {(B & 0x1000) ? "psha" : "pshl",
         "#" + std::to_string((B >> 4) & 0x7F) + "," + Reg2(Reg(B & 0xF))});
    return true;
  }
  if ((B & 0xC000) == 0x4000 && (B & 0x3000) != 0x1000) {
    // pmuls, alone or with padd, psub or pclr.
    if (B & 0x2000)
      Out.push_back(
          {(B & 0x1000) ? "padd" : "psub", Reg2(SxRegs[(B >> 6) & 3]) + "," +
                                               Reg2(SyRegs[(B >> 4) & 3]) +
                                               "," + Reg2(DuRegs[B & 3])});
    else if ((B & 0xF0) == 0x10 && SH4AL)
      Out.push_back({"pclr", Reg2(DuRegs[B & 3])});
    else if ((B & 0xF3) != 0)
      return false;
    Out.push_back({"pmuls", Reg2(SeRegs[(B >> 10) & 3]) + "," +
                                Reg2(SfRegs[(B >> 8) & 3]) + "," +
                                Reg2(SgRegs[(B >> 2) & 3])});
    return true;
  }
  unsigned Hi = B >> 12, Mid = (B >> 8) & 0xF, Nib = (B >> 4) & 0xF;
  const char *Prefix = nullptr;
  switch (Mid & 3) {
  case 2:
    Prefix = "dct";
    Mid -= 1;
    break;
  case 3:
    Prefix = "dcf";
    Mid -= 2;
    break;
  default:
    break;
  }
  bool WantCond = (Mid & 3) == 1;
  for (const OpDesc &D : Ops) {
    if ((D.Class == Cond) != WantCond || D.Hi != Hi || D.Mid != Mid ||
        !ruleHolds(D.Rule, Nib))
      continue;
    std::string Text;
    for (ArgKind K : D.Args) {
      if (K == ArgEnd)
        break;
      if (!Text.empty())
        Text += ',';
      switch (K) {
      case ArgX:
        Text += Reg2(SxRegs[(B >> 6) & 3]);
        break;
      case ArgY:
        Text += Reg2(SyRegs[(B >> 4) & 3]);
        break;
      case ArgN:
        if (!isDzReg(B & 0xF))
          return false;
        Text += Reg2(Reg(B & 0xF));
        break;
      case ArgMACH:
        Text += "mach";
        break;
      case ArgMACL:
        Text += "macl";
        break;
      case ArgEnd:
        break;
      }
    }
    if (Prefix)
      Out.push_back({Prefix, ""});
    Out.push_back({D.Name, Text});
    return true;
  }
  return false;
}

/// The state of encode: the parts that the statement has.
struct EncodeState {
  bool HasX = false, HasY = false; // A movx or nopx; a movy or nopy.
  bool XSingle = false, YSingle = false;
  uint32_t X = 0, Y = 0;
  int Cond = 0; // 1: dct, 2: dcf.
  const Part *PMuls = nullptr;
  const Part *Other = nullptr;
  int OtherCond = 0;
};

/// Returns true if Op is the DSP register R of the table, and sets Idx.
bool matchTable(const Operand &Op, const Reg (&Regs)[4], unsigned &Idx) {
  if (Op.Kind != Operand::DSPReg)
    return false;
  int I = indexOf(Regs, Op.R);
  if (I < 0)
    return false;
  Idx = I;
  return true;
}

/// Encodes a movx or movy part into the state.
bool encodeMove(const Part &P, bool SH4AL, EncodeState &S, std::string &Error) {
  bool IsX = P.Name[3] == 'x';
  bool Long = P.Name.back() == 'l';
  if (P.Ops.size() != 2) {
    Error = "expected two operands";
    return false;
  }
  bool Load = P.Ops[0].Kind == Operand::Mem;
  const Operand &M = Load ? P.Ops[0] : P.Ops[1];
  const Operand &R = Load ? P.Ops[1] : P.Ops[0];
  if (M.Kind != Operand::Mem || R.Kind != Operand::DSPReg) {
    Error = "expected a memory operand and a DSP register";
    return false;
  }
  unsigned Index = IsX ? 8 : 9;
  if (M.Mode == Operand::IncIdx && M.Index != Index) {
    Error = IsX ? "the index register of movx must be r8"
                : "the index register of movy must be r9";
    return false;
  }
  if (IsX ? S.HasX : S.HasY) {
    Error =
        IsX ? "multiple movx specifications" : "multiple movy specifications";
    return false;
  }
  unsigned Mode = M.Mode;
  // The classic form: movx.w with r4 or r5, movy.w with r6 or r7.
  unsigned ClassicBase = IsX ? 4 : 6;
  bool Classic = !Long && (M.Base == ClassicBase || M.Base == ClassicBase + 1);
  unsigned RBit = 0;
  if (Classic) {
    Reg Lo = Load ? (IsX ? X0 : Y0) : A0;
    Reg Hi = Load ? (IsX ? X1 : Y1) : A1;
    if (R.R == Lo || R.R == Hi)
      RBit = R.R == Hi;
    else
      Classic = false;
  }
  uint32_t V;
  if (Classic) {
    if (IsX)
      V = ((M.Base & 1) << 9) | (RBit << 7) | (!Load << 5) | (Mode << 2);
    else
      V = ((M.Base & 1) << 8) | (RBit << 6) | (!Load << 4) | Mode;
  } else {
    unsigned AltBase = IsX ? 0 : 2;
    bool Alt = M.Base == AltBase || M.Base == AltBase + 1;
    if (!Alt && M.Base != ClassicBase && M.Base != ClassicBase + 1) {
      Error = IsX ? "invalid movx address register"
                  : "invalid movy address register";
      return false;
    }
    if (!SH4AL) {
      Error = "this move needs the SH4AL-DSP";
      return false;
    }
    // The register field (bits 7-6).
    static const Reg XLoad[4] = {X0, Y0, X1, Y1};
    static const Reg XStore[4] = {A0, X0, A1, X1};
    static const Reg YLoad[4] = {Y0, Y1, X0, X1};
    static const Reg YStore[4] = {A0, A1, Y0, Y1};
    unsigned RM;
    if (!matchTable(R, IsX ? (Load ? XLoad : XStore) : (Load ? YLoad : YStore),
                    RM)) {
      Error = IsX ? "invalid movx dsp register" : "invalid movy dsp register";
      return false;
    }
    if (IsX) {
      unsigned Op = (Load ? 0 : 2) | Long;
      V = ((M.Base & 1) << 9) | (Alt << 8) | (RM << 6) | (Op << 4) |
          (Mode << 2);
    } else {
      unsigned Op = (Long ? 2 : 0) | !Load;
      V = ((M.Base & 1) << 8) | (Alt << 9) | (RM << 6) | (Op << 4) | Mode;
    }
    (IsX ? S.XSingle : S.YSingle) = true;
  }
  if (IsX) {
    S.HasX = true;
    S.X = V;
  } else {
    S.HasY = true;
    S.Y = V;
  }
  return true;
}

/// Encodes a DSP operation of the third group or pshl/psha with an
/// immediate. CondKind is 0, 1 (dct) or 2 (dcf).
bool encodeOp(const Part &P, int CondKind, bool SH4AL, uint32_t &B,
              std::string &Error) {
  if ((P.Name == "pshl" || P.Name == "psha") && !P.Ops.empty() &&
      P.Ops[0].Kind == Operand::Imm) {
    if (CondKind) {
      Error = "condition not followed by conditionalizable insn";
      return false;
    }
    if (P.Ops.size() != 2 || P.Ops[1].Kind != Operand::DSPReg ||
        !isDzReg(P.Ops[1].R)) {
      Error = "expected #imm and a DSP register";
      return false;
    }
    if (P.Ops[0].ImmVal < -64 || P.Ops[0].ImmVal > 127) {
      Error = "the shift count must be from -64 to 127";
      return false;
    }
    B = (P.Name == "psha" ? 0x1000 : 0) |
        ((uint32_t(P.Ops[0].ImmVal) & 0x7F) << 4) | P.Ops[1].R;
    return true;
  }
  bool NeedsSH4AL = false;
  for (const OpDesc &D : Ops) {
    if (P.Name != D.Name)
      continue;
    if (CondKind && D.Class != Cond)
      continue;
    unsigned NArgs = 0;
    while (NArgs != 3 && D.Args[NArgs] != ArgEnd)
      ++NArgs;
    if (P.Ops.size() != NArgs)
      continue;
    uint32_t Fields = 0;
    bool Match = true;
    for (unsigned I = 0; I != NArgs && Match; ++I) {
      const Operand &Op = P.Ops[I];
      unsigned Idx;
      switch (D.Args[I]) {
      case ArgX:
        Match = matchTable(Op, SxRegs, Idx);
        Fields |= Idx << 6;
        break;
      case ArgY:
        Match = matchTable(Op, SyRegs, Idx);
        Fields |= Idx << 4;
        break;
      case ArgN:
        Match = Op.Kind == Operand::DSPReg && isDzReg(Op.R);
        Fields |= Match ? unsigned(Op.R) : 0;
        break;
      case ArgMACH:
        Match = Op.Kind == Operand::DSPReg && Op.R == MACH;
        break;
      case ArgMACL:
        Match = Op.Kind == Operand::DSPReg && Op.R == MACL;
        break;
      case ArgEnd:
        break;
      }
    }
    if (!Match)
      continue;
    if (D.SH4ALOnly && !SH4AL) {
      NeedsSH4AL = true;
      continue;
    }
    unsigned Mid = D.Mid + (CondKind == 1 ? 1 : CondKind == 2 ? 2 : 0);
    B = (unsigned(D.Hi) << 12) | (Mid << 8) | Fields | ruleBits(D.Rule);
    return true;
  }
  Error = NeedsSH4AL ? "this operation needs the SH4AL-DSP"
          : CondKind ? "condition not followed by conditionalizable insn"
                     : "invalid operands for " + P.Name;
  return false;
}

/// Encodes pmuls with the other operation (padd, psub, pclr or none).
bool encodePMuls(const EncodeState &S, bool SH4AL, uint32_t &B,
                 std::string &Error) {
  const Part &P = *S.PMuls;
  unsigned E, F, G;
  if (P.Ops.size() != 3 || !matchTable(P.Ops[0], SeRegs, E) ||
      !matchTable(P.Ops[1], SfRegs, F) || !matchTable(P.Ops[2], SgRegs, G)) {
    Error = "invalid operands for pmuls";
    return false;
  }
  B = 0x4000 | (E << 10) | (F << 8) | (G << 2);
  if (!S.Other)
    return true;
  const Part &O = *S.Other;
  uint32_t OB;
  if (S.OtherCond || !encodeOp(O, 0, SH4AL, OB, Error)) {
    Error = "insn cannot be combined with pmuls";
    return false;
  }
  unsigned Du;
  if ((OB & 0xEF00) == 0xA100) {
    // padd (0xB1) or psub (0xA1) Sx,Sy,Du.
    B |= (OB & 0x1000) | 0x2000 | (OB & 0xF0);
  } else if ((OB & 0xFF00) == 0x8D00 && SH4AL) {
    // pclr Du.
    B |= 0x10;
  } else {
    Error = "insn cannot be combined with pmuls";
    return false;
  }
  int I = indexOf(DuRegs, Reg(OB & 0xF));
  if (I < 0) {
    Error = "bad combined pmuls output operand";
    return false;
  }
  Du = I;
  B |= Du;
  return true;
}

} // namespace

Reg SuperHDSP::parseRegName(StringRef Name) {
  return StringSwitch<Reg>(Name)
      .Case("a0", A0)
      .Case("a1", A1)
      .Case("x0", X0)
      .Case("x1", X1)
      .Case("y0", Y0)
      .Case("y1", Y1)
      .Case("m0", M0)
      .Case("m1", M1)
      .Case("a0g", A0G)
      .Case("a1g", A1G)
      .Case("mach", MACH)
      .Case("macl", MACL)
      .Default(NoReg);
}

StringRef SuperHDSP::getRegName(Reg R) {
  switch (R) {
  case A0:
    return "a0";
  case A1:
    return "a1";
  case X0:
    return "x0";
  case X1:
    return "x1";
  case Y0:
    return "y0";
  case Y1:
    return "y1";
  case M0:
    return "m0";
  case M1:
    return "m1";
  case A0G:
    return "a0g";
  case A1G:
    return "a1g";
  case MACH:
    return "mach";
  case MACL:
    return "macl";
  case NoReg:
    break;
  }
  return "";
}

bool SuperHDSP::isPartName(StringRef Name) {
  if (Name == "nopx" || Name == "nopy" || Name == "dct" || Name == "dcf" ||
      Name == "pmuls" || Name == "movx.w" || Name == "movx.l" ||
      Name == "movy.w" || Name == "movy.l")
    return true;
  for (const OpDesc &D : Ops)
    if (Name == D.Name)
      return true;
  return false;
}

int SuperHDSP::getFixedOperandCount(StringRef Name) {
  if (Name == "nopx" || Name == "nopy" || Name == "dct" || Name == "dcf")
    return 0;
  return -1;
}

bool SuperHDSP::encode(ArrayRef<Part> Parts, bool SH4AL, Encoding &Out,
                       std::string &Error) {
  EncodeState S;
  for (const Part &P : Parts) {
    StringRef N = P.Name;
    if (N == "dct" || N == "dcf") {
      if (S.Cond) {
        Error = "multiple condition specifications";
        return false;
      }
      S.Cond = N == "dct" ? 1 : 2;
      continue;
    }
    if (S.Cond &&
        (N == "nopx" || N == "nopy" || N.starts_with("mov") || N == "pmuls")) {
      Error = "condition not followed by conditionalizable insn";
      return false;
    }
    if (N == "nopx" || N == "nopy") {
      bool &Has = N == "nopx" ? S.HasX : S.HasY;
      if (Has) {
        Error = N == "nopx" ? "multiple movx specifications"
                            : "multiple movy specifications";
        return false;
      }
      Has = true;
      continue;
    }
    if (N.starts_with("mov")) {
      if (!encodeMove(P, SH4AL, S, Error))
        return false;
      continue;
    }
    if (N == "pmuls") {
      if (S.PMuls) {
        Error = "multiple parallel processing specifications";
        return false;
      }
      S.PMuls = &P;
      continue;
    }
    if (S.Other) {
      Error = "multiple parallel processing specifications";
      return false;
    }
    S.Other = &P;
    S.OtherCond = S.Cond;
    S.Cond = 0;
  }
  if (S.Cond) {
    Error = "condition not followed by conditionalizable insn";
    return false;
  }
  if ((S.XSingle && S.Y) || (S.YSingle && S.X)) {
    Error = S.XSingle ? "insn cannot be combined with non-nopy"
                      : "insn cannot be combined with non-nopx";
    return false;
  }
  uint32_t A = S.X | S.Y;
  if (!S.PMuls && !S.Other) {
    if (!S.HasX && !S.HasY) {
      Error = "expected a DSP instruction";
      return false;
    }
    Out.Is32 = false;
    Out.Value = A;
    return true;
  }
  uint32_t B;
  if (S.PMuls) {
    if (!encodePMuls(S, SH4AL, B, Error))
      return false;
  } else if (!encodeOp(*S.Other, S.OtherCond, SH4AL, B, Error)) {
    return false;
  }
  Out.Is32 = true;
  Out.Value = (A << 16) | B;
  return true;
}

bool SuperHDSP::printDDT(uint32_t A, bool SH4AL, std::string &Out) {
  SmallVector<PartText, 2> Parts;
  if (!decodeDDT(A & 0x3FF, /*Is32=*/false, SH4AL, Parts))
    return false;
  Out = joinParts(Parts);
  return true;
}

bool SuperHDSP::printPPI(uint32_t AB, bool SH4AL, std::string &Out) {
  SmallVector<PartText, 5> Parts;
  if (!decodeOp(AB & 0xFFFF, SH4AL, Parts) ||
      !decodeDDT((AB >> 16) & 0x3FF, /*Is32=*/true, SH4AL, Parts))
    return false;
  Out = joinParts(Parts);
  return true;
}
