//===-- SuperHAsmParser.cpp - Parse SuperH assembly -----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The parser of the GNU SuperH syntax. It splits each operand into the
// tokens of the assembly strings ("@", "(", ")", "+", "-", "#"), registers
// and expressions, and the generated matcher finds the instruction.
//
// The operand forms:
//   rn  @rn  @rn+  @-rn  @(disp,rn)  @(r0,rn)  @(disp,gbr)  @(r0,gbr)
//   #imm  label  @(disp,pc)  @@(disp,tbr)
//
// "@(disp,pc)" becomes the expression ". + disp", so that it is the same as
// a label at that address.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/SuperHDSPCodec.h"
#include "MCTargetDesc/SuperHMCTargetDesc.h"
#include "TargetInfo/SuperHTargetInfo.h"
#include "llvm/ADT/StringExtras.h"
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

// The generated matcher names the register classes with the target name.
namespace llvm {
namespace SuperH {
using namespace SH;
} // namespace SuperH
} // namespace llvm

namespace {

class SuperHAsmParser : public MCTargetAsmParser {
#define GET_ASSEMBLER_HEADER
#include "SuperHGenAsmMatcher.inc"

  /// Match the operands and emit the instruction.
  bool matchAndEmitInstruction(SMLoc IDLoc, unsigned &Opcode,
                               OperandVector &Operands, MCStreamer &Out,
                               uint64_t &ErrorInfo,
                               bool MatchingInlineAsm) override;

  /// Parse a register name, for the CFI directives.
  bool parseRegister(MCRegister &Reg, SMLoc &StartLoc, SMLoc &EndLoc) override;
  ParseStatus tryParseRegister(MCRegister &Reg, SMLoc &StartLoc,
                               SMLoc &EndLoc) override;

  /// Parse the mnemonic and the operands of an instruction.
  bool parseInstruction(ParseInstructionInfo &Info, StringRef Name,
                        SMLoc NameLoc, OperandVector &Operands) override;

  /// No target directives: the generic parser has the GNU directives.
  ParseStatus parseDirective(AsmToken DirectiveID) override {
    return ParseStatus::NoMatch;
  }

  /// Parse one operand and push its parts.
  bool parseOperand(OperandVector &Operands);
  /// Parse the operand that starts with "@".
  bool parseMemOperand(OperandVector &Operands);
  /// If the current token is a register name, return the register and lex
  /// it. Return no register if it is not.
  MCRegister tryMatchRegister();
  /// Parse an SH-DSP double data transfer or parallel instruction. Name is
  /// the first part. Push a token ("dsp.ddt" or "dsp.ppi") and the bits.
  bool parseDSPStatement(StringRef Name, SMLoc NameLoc,
                         OperandVector &Operands);
  /// Parse one operand of a part of a parallel instruction.
  bool parseDSPOperand(SuperHDSP::Operand &Op);

public:
  enum SuperHMatchResultTy {
    Match_Dummy = FIRST_TARGET_MATCH_RESULT_TY,
#define GET_OPERAND_DIAGNOSTIC_TYPES
#include "SuperHGenAsmMatcher.inc"
  };

  /// Make the parser.
  SuperHAsmParser(const MCSubtargetInfo &STI, MCAsmParser &Parser,
                  const MCInstrInfo &MII)
      : MCTargetAsmParser(STI, MII) {
    setAvailableFeatures(ComputeAvailableFeatures(STI.getFeatureBits()));
    // In GNU as for SuperH, ".word" is 16 bits.
    Parser.addAliasForDirective(".word", ".2byte");
    Parser.addAliasForDirective(".uaword", ".2byte");
    Parser.addAliasForDirective(".ualong", ".4byte");
  }
};

/// One parsed operand: a token, a register or an expression.
class SuperHOperand : public MCParsedAsmOperand {
  enum KindTy { Token, Register, Expression } Kind;
  SMLoc StartLoc, EndLoc;
  std::string Tok;
  MCRegister Reg;
  const MCExpr *Expr = nullptr;

public:
  SuperHOperand(KindTy K, SMLoc S, SMLoc E) : Kind(K), StartLoc(S), EndLoc(E) {}

  /// Make a token operand.
  static std::unique_ptr<SuperHOperand> createToken(StringRef Str, SMLoc S) {
    auto Op = std::make_unique<SuperHOperand>(Token, S, S);
    Op->Tok = Str.str();
    return Op;
  }

  /// Make a register operand.
  static std::unique_ptr<SuperHOperand> createReg(MCRegister Reg, SMLoc S,
                                                  SMLoc E) {
    auto Op = std::make_unique<SuperHOperand>(Register, S, E);
    Op->Reg = Reg;
    return Op;
  }

  /// Make an expression operand.
  static std::unique_ptr<SuperHOperand> createExpr(const MCExpr *Expr, SMLoc S,
                                                   SMLoc E) {
    auto Op = std::make_unique<SuperHOperand>(Expression, S, E);
    Op->Expr = Expr;
    return Op;
  }

  bool isToken() const override { return Kind == Token; }
  bool isReg() const override { return Kind == Register; }
  bool isImm() const override { return Kind == Expression; }
  bool isMem() const override { return false; }

  StringRef getToken() const {
    assert(isToken() && "not a token");
    return Tok;
  }
  MCRegister getReg() const override {
    assert(isReg() && "not a register");
    return Reg;
  }
  SMLoc getStartLoc() const override { return StartLoc; }
  SMLoc getEndLoc() const override { return EndLoc; }

  /// Return the value of a constant expression.
  std::optional<int64_t> getConstant() const {
    if (Kind != Expression)
      return std::nullopt;
    if (const auto *CE = dyn_cast<MCConstantExpr>(Expr))
      return CE->getValue();
    return std::nullopt;
  }

  /// A constant from -128 to 255. GNU as takes 128 to 255 as the signed
  /// value with the same low 8 bits.
  bool isSImm8() const {
    std::optional<int64_t> V = getConstant();
    return V && *V >= -128 && *V <= 255;
  }

  /// A constant from -128 to 255. GNU as takes a negative value as its low
  /// 8 bits.
  bool isUImm8() const {
    std::optional<int64_t> V = getConstant();
    return V && *V >= -128 && *V <= 255;
  }

  /// A displacement: a multiple of \p Scale from 0 to (2**Bits - 1) * Scale.
  template <unsigned Bits, unsigned Scale> bool isDisp() const {
    std::optional<int64_t> V = getConstant();
    return V && *V >= 0 && *V <= int64_t(((1u << Bits) - 1) * Scale) &&
           (*V % Scale) == 0;
  }

  /// A bit number from 0 to 7.
  bool isUImm3() const {
    std::optional<int64_t> V = getConstant();
    return V && *V >= 0 && *V <= 7;
  }

  /// A signed 20-bit value shifted left by \p Shift (movi20, movi20s).
  template <unsigned Shift> bool isSImm20() const {
    std::optional<int64_t> V = getConstant();
    return V && isShiftedInt<20, Shift>(*V);
  }

  /// A label or another expression for a PC-relative operand.
  bool isPCRel() const { return Kind == Expression; }

  /// Add a register.
  void addRegOperands(MCInst &Inst, unsigned N) const {
    assert(N == 1 && "one operand");
    Inst.addOperand(MCOperand::createReg(getReg()));
  }

  /// Add an immediate for a constant, or else an expression.
  void addExprOperands(MCInst &Inst, unsigned N) const {
    assert(N == 1 && "one operand");
    if (std::optional<int64_t> V = getConstant())
      Inst.addOperand(MCOperand::createImm(*V));
    else
      Inst.addOperand(MCOperand::createExpr(Expr));
  }

  /// Add an immediate: the bits of an SH-DSP double data transfer or
  /// parallel instruction.
  void addImmOperands(MCInst &Inst, unsigned N) const {
    addExprOperands(Inst, N);
  }

  void print(raw_ostream &OS, const MCAsmInfo &MAI) const override {
    switch (Kind) {
    case Token:
      OS << "Token: " << Tok;
      break;
    case Register:
      OS << "Register: " << Reg.id();
      break;
    case Expression:
      OS << "Expression: ";
      MAI.printExpr(OS, *Expr);
      break;
    }
  }
};

} // end anonymous namespace

#define GET_REGISTER_MATCHER
#define GET_SUBTARGET_FEATURE_NAME
#define GET_MATCHER_IMPLEMENTATION
#define GET_MNEMONIC_SPELL_CHECKER
#include "SuperHGenAsmMatcher.inc"

/// Return true if \p Reg is a register of the SH-DSP.
static bool isDSPRegister(MCRegister Reg) {
  switch (Reg.id()) {
  case SH::DSP_A0:
  case SH::DSP_A1:
  case SH::DSP_A0G:
  case SH::DSP_A1G:
  case SH::DSP_X0:
  case SH::DSP_X1:
  case SH::DSP_Y0:
  case SH::DSP_Y1:
  case SH::DSP_M0:
  case SH::DSP_M1:
  case SH::DSR:
  case SH::MOD:
  case SH::RS:
  case SH::RE:
    return true;
  default:
    return false;
  }
}

/// Return true if \p Reg can be an operand. T, M, Q, S, PC and the single
/// XF registers have names but are not operands, so that labels with those
/// names stay labels.
static bool isOperandRegister(MCRegister Reg) {
  if (!Reg)
    return false;
  switch (Reg.id()) {
  case SH::T:
  case SH::MQ:
  case SH::SBIT:
  case SH::PC:
    return false;
  default:
    break;
  }
  return true;
}

MCRegister SuperHAsmParser::tryMatchRegister() {
  const AsmToken &Tok = getParser().getTok();
  if (Tok.isNot(AsmToken::Identifier))
    return MCRegister();
  MCRegister Reg = MatchRegisterName(Tok.getString().lower());
  if (!isOperandRegister(Reg))
    return MCRegister();
  // The DSP register names are labels when the CPU has no DSP.
  if (isDSPRegister(Reg) && !getSTI().hasFeature(SuperH::FeatureDSP))
    return MCRegister();
  // The single XF registers are not operands.
  for (unsigned I = 0; I != 16; ++I)
    if (Tok.getString().equals_insensitive("xf" + utostr(I)))
      return MCRegister();
  getParser().Lex();
  return Reg;
}

bool SuperHAsmParser::parseRegister(MCRegister &Reg, SMLoc &StartLoc,
                                    SMLoc &EndLoc) {
  if (!tryParseRegister(Reg, StartLoc, EndLoc).isSuccess())
    return Error(StartLoc, "invalid register name");
  return false;
}

ParseStatus SuperHAsmParser::tryParseRegister(MCRegister &Reg,
                                              SMLoc &StartLoc,
                                              SMLoc &EndLoc) {
  StartLoc = getParser().getTok().getLoc();
  EndLoc = getParser().getTok().getEndLoc();
  Reg = tryMatchRegister();
  return Reg ? ParseStatus::Success : ParseStatus::NoMatch;
}

bool SuperHAsmParser::parseMemOperand(OperandVector &Operands) {
  MCAsmParser &P = getParser();
  SMLoc AtLoc = P.getTok().getLoc();
  P.Lex(); // "@"

  // @@(disp,tbr): a second "@" before the parenthesis.
  SMLoc At2Loc;
  if (P.getTok().is(AsmToken::At)) {
    At2Loc = P.getTok().getLoc();
    P.Lex();
    if (P.getTok().isNot(AsmToken::LParen))
      return Error(P.getTok().getLoc(), "expected '(' after '@@'");
  }

  // @-rn
  if (P.getTok().is(AsmToken::Minus)) {
    SMLoc MinusLoc = P.getTok().getLoc();
    P.Lex();
    SMLoc S = P.getTok().getLoc();
    MCRegister Reg = tryMatchRegister();
    if (!Reg)
      return Error(S, "expected a register after '@-'");
    Operands.push_back(SuperHOperand::createToken("@", AtLoc));
    Operands.push_back(SuperHOperand::createToken("-", MinusLoc));
    Operands.push_back(SuperHOperand::createReg(Reg, S, S));
    return false;
  }

  // @rn and @rn+
  if (P.getTok().isNot(AsmToken::LParen)) {
    SMLoc S = P.getTok().getLoc();
    MCRegister Reg = tryMatchRegister();
    if (!Reg)
      return Error(S, "expected a register or '(' after '@'");
    Operands.push_back(SuperHOperand::createToken("@", AtLoc));
    Operands.push_back(SuperHOperand::createReg(Reg, S, S));
    if (P.getTok().is(AsmToken::Plus)) {
      Operands.push_back(
          SuperHOperand::createToken("+", P.getTok().getLoc()));
      P.Lex();
      // @rn+r8: the index register of the DSP moves.
      SMLoc IS = P.getTok().getLoc();
      if (MCRegister Index = tryMatchRegister())
        Operands.push_back(SuperHOperand::createReg(Index, IS, IS));
    }
    return false;
  }

  // @(x,y): x is r0 or a displacement; y is a register, gbr or pc.
  SMLoc LParenLoc = P.getTok().getLoc();
  P.Lex(); // "("
  SMLoc FirstLoc = P.getTok().getLoc();
  MCRegister First = tryMatchRegister();
  const MCExpr *Disp = nullptr;
  SMLoc FirstEnd;
  if (!First && P.parseExpression(Disp, FirstEnd))
    return true;
  if (P.parseToken(AsmToken::Comma, "expected ','"))
    return true;

  SMLoc SecondLoc = P.getTok().getLoc();
  if (P.getTok().is(AsmToken::Identifier) &&
      P.getTok().getString().equals_insensitive("pc")) {
    // @(disp,pc) is the address of the instruction plus disp.
    P.Lex();
    if (P.parseToken(AsmToken::RParen, "expected ')'"))
      return true;
    if (!Disp)
      return Error(FirstLoc, "expected a displacement before ',pc'");
    MCContext &Ctx = getContext();
    MCSymbol *Dot = Ctx.createTempSymbol();
    getStreamer().emitLabel(Dot);
    const MCExpr *Target = MCBinaryExpr::createAdd(
        MCSymbolRefExpr::create(Dot, Ctx), Disp, Ctx);
    Operands.push_back(SuperHOperand::createExpr(Target, AtLoc, SecondLoc));
    return false;
  }

  MCRegister Second = tryMatchRegister();
  if (!Second)
    return Error(SecondLoc, "expected a register, 'gbr' or 'pc'");
  SMLoc RParenLoc = P.getTok().getLoc();
  if (P.parseToken(AsmToken::RParen, "expected ')'"))
    return true;

  Operands.push_back(SuperHOperand::createToken("@", AtLoc));
  if (At2Loc.isValid())
    Operands.push_back(SuperHOperand::createToken("@", At2Loc));
  Operands.push_back(SuperHOperand::createToken("(", LParenLoc));
  if (First)
    Operands.push_back(SuperHOperand::createReg(First, FirstLoc, FirstLoc));
  else
    Operands.push_back(SuperHOperand::createExpr(Disp, FirstLoc, FirstEnd));
  Operands.push_back(SuperHOperand::createReg(Second, SecondLoc, SecondLoc));
  Operands.push_back(SuperHOperand::createToken(")", RParenLoc));
  return false;
}

bool SuperHAsmParser::parseOperand(OperandVector &Operands) {
  MCAsmParser &P = getParser();
  SMLoc S = P.getTok().getLoc();

  if (P.getTok().is(AsmToken::At))
    return parseMemOperand(Operands);

  // #imm
  if (P.getTok().is(AsmToken::Hash)) {
    Operands.push_back(SuperHOperand::createToken("#", S));
    P.Lex();
    SMLoc ES = P.getTok().getLoc(), E;
    const MCExpr *Expr;
    if (P.parseExpression(Expr, E))
      return true;
    Operands.push_back(SuperHOperand::createExpr(Expr, ES, E));
    return false;
  }

  if (MCRegister Reg = tryMatchRegister()) {
    Operands.push_back(SuperHOperand::createReg(Reg, S, S));
    return false;
  }

  // A label or another expression.
  SMLoc E;
  const MCExpr *Expr;
  if (P.parseExpression(Expr, E))
    return true;
  Operands.push_back(SuperHOperand::createExpr(Expr, S, E));
  return false;
}

bool SuperHAsmParser::parseInstruction(ParseInstructionInfo &Info,
                                       StringRef Name, SMLoc NameLoc,
                                       OperandVector &Operands) {
  MCAsmParser &P = getParser();
  // "cmp/eq", "bt/s": the lexer stops the name at "/".
  std::string Mnemonic = Name.lower();
  while (P.getTok().is(AsmToken::Slash)) {
    P.Lex();
    if (P.getTok().isNot(AsmToken::Identifier))
      return Error(P.getTok().getLoc(), "expected a mnemonic after '/'");
    Mnemonic += "/" + P.getTok().getString().lower();
    P.Lex();
  }
  if (getSTI().hasFeature(SuperH::FeatureDSP) &&
      SuperHDSP::isPartName(Mnemonic))
    return parseDSPStatement(Mnemonic, NameLoc, Operands);
  Operands.push_back(SuperHOperand::createToken(Mnemonic, NameLoc));

  if (P.getTok().is(AsmToken::EndOfStatement)) {
    P.Lex();
    return false;
  }

  if (parseOperand(Operands))
    return true;
  while (P.getTok().is(AsmToken::Comma)) {
    P.Lex();
    if (parseOperand(Operands))
      return true;
  }
  if (P.getTok().isNot(AsmToken::EndOfStatement))
    return Error(P.getTok().getLoc(), "unexpected token in operand list");
  P.Lex();
  return false;
}

bool SuperHAsmParser::parseDSPOperand(SuperHDSP::Operand &Op) {
  MCAsmParser &P = getParser();
  SMLoc S = P.getTok().getLoc();
  if (P.getTok().is(AsmToken::Hash)) {
    P.Lex();
    const MCExpr *Expr;
    SMLoc E;
    if (P.parseExpression(Expr, E))
      return true;
    int64_t V;
    if (!Expr->evaluateAsAbsolute(V))
      return Error(S, "the shift count must be a constant");
    Op.Kind = SuperHDSP::Operand::Imm;
    Op.ImmVal = V;
    return false;
  }
  if (P.getTok().is(AsmToken::At)) {
    P.Lex();
    SMLoc RS = P.getTok().getLoc();
    MCRegister Base = tryMatchRegister();
    if (!Base || Base < SH::R0 || Base > SH::R15)
      return Error(RS, "expected a general register after '@'");
    Op.Kind = SuperHDSP::Operand::Mem;
    Op.Base = Base - SH::R0;
    Op.Mode = SuperHDSP::Operand::Ind;
    if (P.getTok().is(AsmToken::Plus)) {
      P.Lex();
      Op.Mode = SuperHDSP::Operand::Inc;
      if (P.getTok().is(AsmToken::Identifier)) {
        StringRef I = P.getTok().getString();
        if (I.equals_insensitive("r8") || I.equals_insensitive("r9")) {
          Op.Mode = SuperHDSP::Operand::IncIdx;
          Op.Index = I.back() - '0';
          P.Lex();
        }
      }
    }
    return false;
  }
  if (P.getTok().is(AsmToken::Identifier)) {
    SuperHDSP::Reg R = SuperHDSP::parseRegName(P.getTok().getString().lower());
    if (R != SuperHDSP::NoReg) {
      P.Lex();
      Op.Kind = SuperHDSP::Operand::DSPReg;
      Op.R = R;
      return false;
    }
  }
  return Error(S, "expected a DSP register, '#imm' or a memory operand");
}

bool SuperHAsmParser::parseDSPStatement(StringRef Name, SMLoc NameLoc,
                                        OperandVector &Operands) {
  MCAsmParser &P = getParser();
  SmallVector<SuperHDSP::Part, 4> Parts;
  std::string PartName = Name.str();
  for (;;) {
    SuperHDSP::Part Part;
    Part.Name = PartName;
    if (SuperHDSP::getFixedOperandCount(PartName) != 0) {
      SuperHDSP::Operand Op;
      if (parseDSPOperand(Op))
        return true;
      Part.Ops.push_back(Op);
      while (P.getTok().is(AsmToken::Comma)) {
        P.Lex();
        if (parseDSPOperand(Op))
          return true;
        Part.Ops.push_back(Op);
      }
    }
    Parts.push_back(std::move(Part));
    if (P.getTok().is(AsmToken::EndOfStatement))
      break;
    if (P.getTok().isNot(AsmToken::Identifier) ||
        !SuperHDSP::isPartName(P.getTok().getString().lower()))
      return Error(P.getTok().getLoc(),
                   "unrecognized characters at end of parallel processing "
                   "insn");
    PartName = P.getTok().getString().lower();
    P.Lex();
  }
  P.Lex(); // EndOfStatement

  SuperHDSP::Encoding Enc;
  std::string Err;
  if (!SuperHDSP::encode(Parts, getSTI().hasFeature(SuperH::FeatureSH4A), Enc,
                         Err))
    return Error(NameLoc, Err);
  Operands.push_back(
      SuperHOperand::createToken(Enc.Is32 ? "dsp.ppi" : "dsp.ddt", NameLoc));
  Operands.push_back(SuperHOperand::createExpr(
      MCConstantExpr::create(Enc.Value, getContext()), NameLoc, NameLoc));
  return false;
}

/// Return the message for an operand that the matcher refused.
static const char *getOperandDiagnostic(unsigned MatchResult) {
  switch (MatchResult) {
  case SuperHAsmParser::Match_InvalidSImm8:
    return "the immediate must be from -128 to 255";
  case SuperHAsmParser::Match_InvalidUImm8:
    return "the immediate must be from -128 to 255";
  case SuperHAsmParser::Match_InvalidDisp4x1:
  case SuperHAsmParser::Match_InvalidDisp4x2:
  case SuperHAsmParser::Match_InvalidDisp4x4:
  case SuperHAsmParser::Match_InvalidDisp8x1:
  case SuperHAsmParser::Match_InvalidDisp8x2:
  case SuperHAsmParser::Match_InvalidDisp8x4:
  case SuperHAsmParser::Match_InvalidDisp8x8:
  case SuperHAsmParser::Match_InvalidDisp4x8:
  case SuperHAsmParser::Match_InvalidDisp12x1:
  case SuperHAsmParser::Match_InvalidDisp12x2:
  case SuperHAsmParser::Match_InvalidDisp12x4:
  case SuperHAsmParser::Match_InvalidDisp12x8:
    // An operand can match more than one form, so the message does not give
    // the range of one form.
    return "the displacement is out of range or is not a multiple of the "
           "access size";
  case SuperHAsmParser::Match_InvalidUImm3:
    return "the bit number must be from 0 to 7";
  case SuperHAsmParser::Match_InvalidSImm20s0:
    return "the immediate must be from -524288 to 524287";
  case SuperHAsmParser::Match_InvalidSImm20s8:
    return "the immediate must be a multiple of 256 from -134217728 to "
           "134217472";
  case SuperHAsmParser::Match_InvalidPCRel:
    return "expected a label or @(disp,pc)";
  default:
    return nullptr;
  }
}

bool SuperHAsmParser::matchAndEmitInstruction(SMLoc IDLoc, unsigned &Opcode,
                                              OperandVector &Operands,
                                              MCStreamer &Out,
                                              uint64_t &ErrorInfo,
                                              bool MatchingInlineAsm) {
  MCInst Inst;
  FeatureBitset MissingFeatures;
  unsigned Result = MatchInstructionImpl(Operands, Inst, ErrorInfo,
                                         MissingFeatures, MatchingInlineAsm);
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
  case Match_MnemonicFail: {
    FeatureBitset FBS = ComputeAvailableFeatures(getSTI().getFeatureBits());
    std::string Suggestion = SuperHMnemonicSpellCheck(
        ((SuperHOperand &)*Operands[0]).getToken(), FBS, 0);
    return Error(IDLoc, "invalid instruction" + Suggestion);
  }
  default:
    break;
  }

  SMLoc ErrorLoc = IDLoc;
  if (ErrorInfo != ~0ULL) {
    if (ErrorInfo >= Operands.size())
      return Error(IDLoc, "too few operands for instruction");
    ErrorLoc = ((SuperHOperand &)*Operands[ErrorInfo]).getStartLoc();
    if (ErrorLoc == SMLoc())
      ErrorLoc = IDLoc;
  }
  if (const char *Msg = getOperandDiagnostic(Result))
    return Error(ErrorLoc, Msg);
  return Error(ErrorLoc, "invalid operand for instruction");
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeSuperHAsmParser() {
  RegisterMCAsmParser<SuperHAsmParser> X(getTheSuperHTarget());
  RegisterMCAsmParser<SuperHAsmParser> Y(getTheSuperHLETarget());
}
