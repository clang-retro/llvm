//===-- AlphaAsmParser.cpp - Parse Alpha assembly ---------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file parses Alpha assembly in the syntax of the GNU assembler:
//
//   ldq   t0, 16(sp)
//   ldah  t1, %hi(sym)(zero)
//   lda   t1, %lo(sym)(t1)
//   addt/su f0, f1, f2
//   jsr   ra, (t12), func
//
// A register is a software name (v0, t0, sp, zero, f0), "$N", "$fN" or "rN".
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/AlphaMCAsmInfo.h"
#include "MCTargetDesc/AlphaMCTargetDesc.h"
#include "TargetInfo/AlphaTargetInfo.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCParser/AsmLexer.h"
#include "llvm/MC/MCParser/MCAsmParser.h"
#include "llvm/MC/MCParser/MCParsedAsmOperand.h"
#include "llvm/MC/MCParser/MCTargetAsmParser.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;

namespace {

/// One parsed operand: a token, a register or an immediate expression.
class AlphaOperand : public MCParsedAsmOperand {
  enum KindTy { Token, Register, Immediate } Kind;
  SMLoc StartLoc, EndLoc;
  StringRef Tok;
  MCRegister Reg;
  const MCExpr *Imm = nullptr;

  AlphaOperand(KindTy K, SMLoc S, SMLoc E) : Kind(K), StartLoc(S), EndLoc(E) {}

  /// Return true if the operand is a constant that \p Pred accepts.
  template <typename PredT> bool isConstImm(PredT Pred) const {
    int64_t Value;
    return isImm() && Imm->evaluateAsAbsolute(Value) && Pred(Value);
  }

  /// Return true if the operand is a symbolic expression or a constant that
  /// \p Pred accepts.
  template <typename PredT> bool isImmOrSymbol(PredT Pred) const {
    if (!isImm())
      return false;
    int64_t Value;
    return Imm->evaluateAsAbsolute(Value) ? Pred(Value) : true;
  }

public:
  /// Make a token operand. \p Str must live as long as the operand.
  static std::unique_ptr<AlphaOperand> createToken(StringRef Str, SMLoc S) {
    auto Op = std::make_unique<AlphaOperand>(AlphaOperand(Token, S, S));
    Op->Tok = Str;
    return Op;
  }

  /// Make a register operand.
  static std::unique_ptr<AlphaOperand> createReg(MCRegister R, SMLoc S,
                                                 SMLoc E) {
    auto Op = std::make_unique<AlphaOperand>(AlphaOperand(Register, S, E));
    Op->Reg = R;
    return Op;
  }

  /// Make an immediate operand.
  static std::unique_ptr<AlphaOperand> createImm(const MCExpr *Val, SMLoc S,
                                                 SMLoc E) {
    auto Op = std::make_unique<AlphaOperand>(AlphaOperand(Immediate, S, E));
    Op->Imm = Val;
    return Op;
  }

  bool isToken() const override { return Kind == Token; }
  bool isReg() const override { return Kind == Register; }
  bool isImm() const override { return Kind == Immediate; }
  bool isMem() const override { return false; }
  SMLoc getStartLoc() const override { return StartLoc; }
  SMLoc getEndLoc() const override { return EndLoc; }
  MCRegister getReg() const override { return Reg; }
  StringRef getToken() const { return Tok; }

  /// A displacement: a signed 16-bit constant or a symbolic expression.
  bool isSImm16() const {
    if (!isImm())
      return false;
    int64_t Value;
    if (Imm->evaluateAsAbsolute(Value))
      return isInt<16>(Value);
    // A symbol needs %hi() or %lo().
    const auto *SE = dyn_cast<MCSpecifierExpr>(Imm);
    return SE && SE->getSpecifier() != Alpha::S_None;
  }
  /// The literal of an operate instruction: an 8-bit constant.
  bool isUImm8() const {
    return isConstImm([](int64_t V) { return isUInt<8>(V); });
  }
  /// A branch target: a label or a 21-bit word displacement.
  bool isBrTarget() const {
    return isImmOrSymbol([](int64_t V) { return isInt<21>(V); });
  }
  /// A jump hint: a label or a 14-bit constant.
  bool isHint() const {
    return isImmOrSymbol([](int64_t V) { return isUInt<14>(V); });
  }
  /// The function number of CALL_PAL: a 26-bit constant.
  bool isUImm26() const {
    return isConstImm([](int64_t V) { return isUInt<26>(V); });
  }

  /// Add the register to \p Inst.
  void addRegOperands(MCInst &Inst, unsigned N) const {
    assert(N == 1 && "Invalid number of operands!");
    Inst.addOperand(MCOperand::createReg(getReg()));
  }

  /// Add the constant, or else the expression, to \p Inst.
  void addImmOperands(MCInst &Inst, unsigned N) const {
    assert(N == 1 && "Invalid number of operands!");
    int64_t Value;
    if (Imm->evaluateAsAbsolute(Value))
      Inst.addOperand(MCOperand::createImm(Value));
    else
      Inst.addOperand(MCOperand::createExpr(Imm));
  }

  void print(raw_ostream &OS, const MCAsmInfo &MAI) const override {
    switch (Kind) {
    case Token:
      OS << "Token: " << Tok;
      break;
    case Register:
      OS << "Reg: " << Reg.id();
      break;
    case Immediate:
      OS << "Imm: ";
      MAI.printExpr(OS, *Imm);
      break;
    }
  }
};

/// The Alpha assembly parser.
class AlphaAsmParser : public MCTargetAsmParser {
#define GET_ASSEMBLER_HEADER
#include "AlphaGenAsmMatcher.inc"

public:
  /// The results of the matcher, with one diagnostic for each operand class.
  enum AlphaMatchResultTy {
    Match_Dummy = FIRST_TARGET_MATCH_RESULT_TY,
#define GET_OPERAND_DIAGNOSTIC_TYPES
#include "AlphaGenAsmMatcher.inc"
#undef GET_OPERAND_DIAGNOSTIC_TYPES
  };

private:
  /// Parse a register at the current token. Return NoMatch, without
  /// consuming tokens, if the token is not a register.
  ParseStatus parseAnyRegister(MCRegister &Reg, SMLoc &S, SMLoc &E);

  /// Parse "%hi(expr)" or "%lo(expr)".
  bool parseSpecifierExpr(const MCExpr *&Res, SMLoc &E);

  /// Parse "(reg)" and add its three operands.
  bool parseParenRegister(OperandVector &Operands);

  /// Parse one operand of an instruction.
  bool parseOperand(OperandVector &Operands);

public:
  AlphaAsmParser(const MCSubtargetInfo &STI, MCAsmParser &Parser,
                 const MCInstrInfo &MII)
      : MCTargetAsmParser(STI, MII) {
    setAvailableFeatures(ComputeAvailableFeatures(STI.getFeatureBits()));
  }

  bool parseRegister(MCRegister &Reg, SMLoc &StartLoc, SMLoc &EndLoc) override;
  ParseStatus tryParseRegister(MCRegister &Reg, SMLoc &StartLoc,
                               SMLoc &EndLoc) override;
  bool parseInstruction(ParseInstructionInfo &Info, StringRef Name,
                        SMLoc NameLoc, OperandVector &Operands) override;
  bool matchAndEmitInstruction(SMLoc IDLoc, unsigned &Opcode,
                               OperandVector &Operands, MCStreamer &Out,
                               uint64_t &ErrorInfo,
                               bool MatchingInlineAsm) override;
};

} // namespace

#define GET_REGISTER_MATCHER
#define GET_SUBTARGET_FEATURE_NAME
#define GET_MATCHER_IMPLEMENTATION
#include "AlphaGenAsmMatcher.inc"

/// Return the register that \p Name names, without a "$" prefix. Accept the
/// software names, "N", "fN" and "rN".
static MCRegister matchAlphaRegisterName(StringRef Name) {
  std::string Lower = Name.lower();
  if (MCRegister Reg = MatchRegisterName(Lower))
    return Reg;
  if (Lower == "pv")
    return Alpha::R27;
  if (Lower == "s6")
    return Alpha::R15;
  StringRef Ref(Lower);
  unsigned Num;
  if (!Ref.getAsInteger(10, Num) && Num < 32)
    return Alpha::R0 + Num;
  if (Ref.consume_front("r") && !Ref.getAsInteger(10, Num) && Num < 32)
    return Alpha::R0 + Num;
  return MCRegister();
}

ParseStatus AlphaAsmParser::parseAnyRegister(MCRegister &Reg, SMLoc &S,
                                             SMLoc &E) {
  MCAsmParser &P = getParser();
  const AsmToken &Tok = P.getTok();
  S = Tok.getLoc();

  if (Tok.is(AsmToken::Dollar)) {
    // "$N", "$fN" or "$name": the next token holds the name.
    const AsmToken &Next = P.getLexer().peekTok();
    if (!Next.is(AsmToken::Integer) && !Next.is(AsmToken::Identifier))
      return ParseStatus::NoMatch;
    Reg = matchAlphaRegisterName(Next.getString());
    if (!Reg)
      return ParseStatus::NoMatch;
    P.Lex(); // '$'
    E = P.getTok().getEndLoc();
    P.Lex(); // The name.
    return ParseStatus::Success;
  }

  if (!Tok.is(AsmToken::Identifier))
    return ParseStatus::NoMatch;
  Reg = matchAlphaRegisterName(Tok.getString());
  // A bare number is not a register.
  if (!Reg || isDigit(Tok.getString().front()))
    return ParseStatus::NoMatch;
  E = Tok.getEndLoc();
  P.Lex();
  return ParseStatus::Success;
}

bool AlphaAsmParser::parseRegister(MCRegister &Reg, SMLoc &StartLoc,
                                   SMLoc &EndLoc) {
  if (!tryParseRegister(Reg, StartLoc, EndLoc).isSuccess())
    return Error(StartLoc, "invalid register name");
  return false;
}

ParseStatus AlphaAsmParser::tryParseRegister(MCRegister &Reg, SMLoc &StartLoc,
                                             SMLoc &EndLoc) {
  return parseAnyRegister(Reg, StartLoc, EndLoc);
}

bool AlphaAsmParser::parseSpecifierExpr(const MCExpr *&Res, SMLoc &E) {
  MCAsmParser &P = getParser();
  P.Lex(); // '%'
  SMLoc NameLoc = P.getTok().getLoc();
  if (!P.getTok().is(AsmToken::Identifier))
    return Error(NameLoc, "expected 'hi' or 'lo' after '%'");
  Alpha::Specifier Spec =
      StringSwitch<Alpha::Specifier>(P.getTok().getString().lower())
          .Case("hi", Alpha::S_HI)
          .Case("lo", Alpha::S_LO)
          .Default(Alpha::S_None);
  if (Spec == Alpha::S_None)
    return Error(NameLoc, "unknown operator; expected %hi or %lo");
  P.Lex();
  if (parseToken(AsmToken::LParen, "expected '('"))
    return true;
  const MCExpr *Sub;
  if (P.parseExpression(Sub))
    return true;
  E = P.getTok().getEndLoc();
  if (parseToken(AsmToken::RParen, "expected ')'"))
    return true;
  Res = MCSpecifierExpr::create(Sub, Spec, getContext());
  return false;
}

bool AlphaAsmParser::parseParenRegister(OperandVector &Operands) {
  MCAsmParser &P = getParser();
  Operands.push_back(AlphaOperand::createToken("(", P.getTok().getLoc()));
  P.Lex(); // '('
  MCRegister Reg;
  SMLoc S, E;
  if (!parseAnyRegister(Reg, S, E).isSuccess())
    return Error(P.getTok().getLoc(), "expected a register");
  Operands.push_back(AlphaOperand::createReg(Reg, S, E));
  Operands.push_back(AlphaOperand::createToken(")", P.getTok().getLoc()));
  return parseToken(AsmToken::RParen, "expected ')'");
}

bool AlphaAsmParser::parseOperand(OperandVector &Operands) {
  MCAsmParser &P = getParser();
  SMLoc S = P.getTok().getLoc(), E;

  // A register.
  MCRegister Reg;
  ParseStatus RS = parseAnyRegister(Reg, S, E);
  if (RS.isSuccess()) {
    Operands.push_back(AlphaOperand::createReg(Reg, S, E));
    return false;
  }

  // "(reg)": the base of a jump or a memory operand with no displacement.
  if (P.getTok().is(AsmToken::LParen)) {
    const AsmToken &Next = P.getLexer().peekTok();
    if ((Next.is(AsmToken::Identifier) &&
         matchAlphaRegisterName(Next.getString())) ||
        Next.is(AsmToken::Dollar))
      return parseParenRegister(Operands);
  }

  // An expression, with an optional "(reg)" base.
  const MCExpr *Expr;
  if (P.getTok().is(AsmToken::Percent)) {
    if (parseSpecifierExpr(Expr, E))
      return true;
  } else if (P.parseExpression(Expr, E)) {
    return true;
  }
  Operands.push_back(AlphaOperand::createImm(Expr, S, E));
  if (P.getTok().is(AsmToken::LParen))
    return parseParenRegister(Operands);
  return false;
}

bool AlphaAsmParser::parseInstruction(ParseInstructionInfo &Info,
                                      StringRef Name, SMLoc NameLoc,
                                      OperandVector &Operands) {
  MCAsmParser &P = getParser();

  // A qualifier, such as "/su" in "addt/su", is part of the mnemonic.
  std::string Mnemonic = Name.lower();
  while (P.getTok().is(AsmToken::Slash)) {
    P.Lex();
    if (!P.getTok().is(AsmToken::Identifier))
      return Error(P.getTok().getLoc(), "expected an instruction qualifier");
    Mnemonic += "/" + P.getTok().getString().lower();
    P.Lex();
  }
  Operands.push_back(AlphaOperand::createToken(
      getContext().allocateString(Mnemonic), NameLoc));

  if (P.getTok().is(AsmToken::EndOfStatement)) {
    P.Lex();
    return false;
  }

  if (parseOperand(Operands))
    return true;
  while (parseOptionalToken(AsmToken::Comma))
    if (parseOperand(Operands))
      return true;

  if (!P.getTok().is(AsmToken::EndOfStatement))
    return Error(P.getTok().getLoc(), "unexpected token in operand list");
  P.Lex();
  return false;
}

bool AlphaAsmParser::matchAndEmitInstruction(SMLoc IDLoc, unsigned &Opcode,
                                             OperandVector &Operands,
                                             MCStreamer &Out,
                                             uint64_t &ErrorInfo,
                                             bool MatchingInlineAsm) {
  MCInst Inst;
  FeatureBitset MissingFeatures;
  unsigned Result = MatchInstructionImpl(Operands, Inst, ErrorInfo,
                                         MissingFeatures, MatchingInlineAsm);

  /// Return the location of the operand that failed to match.
  auto OperandLoc = [&]() {
    if (ErrorInfo != ~0ULL && ErrorInfo < Operands.size())
      return Operands[ErrorInfo]->getStartLoc();
    return IDLoc;
  };

  switch (Result) {
  case Match_Success:
    Inst.setLoc(IDLoc);
    Out.emitInstruction(Inst, getSTI());
    Opcode = Inst.getOpcode();
    return false;
  case Match_MissingFeature: {
    std::string Msg = "instruction requires:";
    for (unsigned I = 0, E = MissingFeatures.size(); I != E; ++I)
      if (MissingFeatures[I])
        Msg += std::string(" ") + getSubtargetFeatureName(I);
    return Error(IDLoc, Msg);
  }
  case Match_MnemonicFail:
    return Error(IDLoc, "invalid instruction mnemonic");
  case Match_InvalidSImm16:
    return Error(OperandLoc(), "displacement must be in the range "
                               "[-32768, 32767] or use %hi() or %lo()");
  case Match_InvalidUImm8:
    return Error(OperandLoc(), "literal must be in the range [0, 255]");
  case Match_InvalidBrTarget:
    return Error(OperandLoc(), "branch target must be a label or a "
                               "21-bit word displacement");
  case Match_InvalidHint:
    return Error(OperandLoc(), "hint must be a label or in the range "
                               "[0, 16383]");
  case Match_InvalidUImm26:
    return Error(OperandLoc(), "function must be in the range "
                               "[0, 67108863]");
  case Match_InvalidOperand:
  default:
    return Error(OperandLoc(), "invalid operand for instruction");
  }
}

/// Register the Alpha assembly parser.
extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeAlphaAsmParser() {
  RegisterMCAsmParser<AlphaAsmParser> X(getTheAlphaTarget());
}
