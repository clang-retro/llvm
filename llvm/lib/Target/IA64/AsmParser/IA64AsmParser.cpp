//===-- IA64AsmParser.cpp - Parse IA-64 assembly to MCInst instructions --===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The IA-64 assembly parser reads the GNU as syntax:
//
//   [(qp)] mnemonic[.completers] [targets =] sources [;;]
//
// It finds the forms of the mnemonic in IA64AsmTable.def, selects the first
// form that the operands match, and encodes the slot. The result is a
// RAWSLOT pseudo, which IA64ELFStreamer packs into bundles. A ';;' becomes a
// STOP pseudo. '{' and '}' with a template directive (.mii, .mlx, ...) make
// an explicit bundle.
//
// The parser does not add stops by itself: the source must have a ';;'
// where a dependency needs one.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/IA64AsmTable.h"
#include "MCTargetDesc/IA64DepCheck.h"
#include "MCTargetDesc/IA64FixupKinds.h"
#include "MCTargetDesc/IA64MCAsmInfo.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "MCTargetDesc/IA64TargetStreamer.h"
#include "MCTargetDesc/IA64UnwindInfo.h"
#include "TargetInfo/IA64TargetInfo.h"
#include "llvm/ADT/APFloat.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCParser/AsmLexer.h"
#include "llvm/MC/MCParser/MCAsmParser.h"
#include "llvm/MC/MCParser/MCParsedAsmOperand.h"
#include "llvm/MC/MCParser/MCTargetAsmParser.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCSymbolELF.h"
#include "llvm/MC/MCValue.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include <optional>

using namespace llvm;
using namespace llvm::IA64;

namespace {

/// What the parser does with a dependency violation: put a stop before the
/// instruction (auto, the default and the .auto directive), or give a
/// warning (the .explicit directive). These are the modes of GNU as.
enum class DVMode { Auto, Explicit, None };

/// An operand of the statement that the parser reads.
struct IA64Opnd {
  enum KindTy { GR, FR, PR, BR, AR, CR, Mem, Ind, Key, Expr } Kind;
  /// The register number (GR, FR, PR, BR, AR, CR, Mem, and the index
  /// register of Ind).
  unsigned Num = 0;
  /// The expression (Expr).
  const MCExpr *Value = nullptr;
  /// The name (Key), such as "pr", "psr.um" or "@rev", or the register
  /// file (Ind), such as "rr".
  StringRef Name;
  SMLoc Loc;
};

/// The MCParsedAsmOperand of the generic parser. The IA-64 parser encodes
/// the instruction in parseInstruction, so this only holds the mnemonic.
class IA64Operand : public MCParsedAsmOperand {
  StringRef Tok;
  SMLoc Loc;

public:
  /// Make a token operand for \p T at \p L.
  IA64Operand(StringRef T, SMLoc L) : Tok(T), Loc(L) {}
  bool isToken() const override { return true; }
  bool isImm() const override { return false; }
  bool isReg() const override { return false; }
  MCRegister getReg() const override { return MCRegister(); }
  bool isMem() const override { return false; }
  SMLoc getStartLoc() const override { return Loc; }
  SMLoc getEndLoc() const override { return Loc; }
  /// Print the token.
  void print(raw_ostream &OS, const MCAsmInfo &) const override { OS << Tok; }
};

/// The template codes (without stops) and their slot units.
struct TemplateName {
  StringRef Name;
  unsigned Code;
};
const TemplateName TemplateNames[] = {
    {".mii", 0x00}, {".mlx", 0x04}, {".mmi", 0x08}, {".mfi", 0x0c},
    {".mmf", 0x0e}, {".mib", 0x10}, {".mbb", 0x12}, {".bbb", 0x16},
    {".mmb", 0x18}, {".mfb", 0x1c},
};

class IA64AsmParser : public MCTargetAsmParser {
  /// The stacked frame of the last alloc or .regstk: the names in0-inN,
  /// loc0-locN and out0-outN depend on it.
  unsigned FrameIns = 0, FrameLocals = 0, FrameOuts = 0;
  /// The instruction that parseInstruction encoded, for
  /// matchAndEmitInstruction.
  std::optional<MCInst> Pending;
  /// A ';;' follows the pending instruction, or the statement is ';;'.
  bool PendingStop = false;
  /// A stop comes before the pending instruction (alloc).
  bool StopBefore = false;
  /// True between '{' and '}'.
  bool InBundle = false;
  /// An instruction in the open bundle must end a group.
  bool StopAtBundleEnd = false;

  /// The resources of the pending instruction.
  std::optional<DepInfo> PendingDep;
  /// The open instruction group and the predicate relations.
  DepTracker Deps;
  /// The dependency mode: .auto, .explicit and .default change it.
  DVMode Mode = DVMode::Auto;
  /// The group ends of the streamer that the tracker knows.
  unsigned SeenBreaks = 0;

  /// Write a stop and end the group of the tracker.
  void emitStop(MCStreamer &Out);
  /// Check the pending instruction for dependency violations: put a stop
  /// before it or give a warning, as the mode tells.
  void checkDependencies(MCStreamer &Out);
  /// Parse the operands of .pred.rel (\p D is the directive name).
  bool parsePredRel(StringRef D);

  /// The IA-64 target streamer.
  IA64TargetStreamer &getTS() {
    return static_cast<IA64TargetStreamer &>(
        *getParser().getStreamer().getTargetStreamer());
  }

  /// Parse a register name. Return the kind and the number, or false.
  bool lookupRegister(StringRef Name, IA64Opnd::KindTy &Kind, unsigned &Num);
  /// Parse one operand of an instruction.
  bool parseOperand(IA64Opnd &Op);
  /// Parse an expression that can start with a relocation specifier, such
  /// as @ltoff(sym) or @ltoff(@fptr(f)).
  bool parseIA64Expr(const MCExpr *&Res);
  /// Try to encode \p Ops with form \p Insn. Return false if they do not
  /// match the form.
  bool encodeForm(const AsmInsn &Insn, ArrayRef<IA64Opnd> Ops, unsigned NumDefs,
                  unsigned QP, MCInst &Out);
  /// Encode 'alloc r1 = ar.pfs, i, l, o, r' and remember the frame.
  bool parseAlloc(SMLoc NameLoc, unsigned QP);
  /// Parse a data directive in instruction position (dataN, realN,
  /// string, stringz). Return true on error; set \p Handled if it was one.
  bool parseDataStatement(StringRef Name, SMLoc Loc, bool &Handled);
  /// Eat the rest of the statement (an unwind or hint directive).
  void eatStatement();
  /// The names of the open .proc.
  SmallVector<MCSymbol *, 2> ProcSyms;
  /// Parse an unwind directive \p D and forward it to the target streamer.
  /// Return ParseStatus::NoMatch if \p D is not one.
  ParseStatus parseUnwindDirective(StringRef D, SMLoc Loc);

public:
  enum IA64MatchResultTy {
    Match_Dummy = FIRST_TARGET_MATCH_RESULT_TY,
  };

  /// Make the parser and set the lexer for the IA-64 syntax.
  IA64AsmParser(const MCSubtargetInfo &STI, MCAsmParser &Parser,
                const MCInstrInfo &MII)
      : MCTargetAsmParser(STI, MII) {
    MCAsmParserExtension::Initialize(Parser);
  }

  /// A statement can start with '(' (a predicate) or a brace (a bundle).
  bool tokenIsStartOfStatement(AsmToken::TokenKind Token) override {
    return Token == AsmToken::LParen || Token == AsmToken::LCurly ||
           Token == AsmToken::RCurly;
  }

  bool parseRegister(MCRegister &Reg, SMLoc &StartLoc, SMLoc &EndLoc) override;
  ParseStatus tryParseRegister(MCRegister &Reg, SMLoc &StartLoc,
                               SMLoc &EndLoc) override;
  bool parseInstruction(ParseInstructionInfo &Info, StringRef Name,
                        SMLoc NameLoc, OperandVector &Operands) override;
  /// A label starts a new path: forget the predicate relations.
  void onLabelParsed(MCSymbol *Symbol) override { Deps.startPath(); }
  ParseStatus parseDirective(AsmToken DirectiveID) override;
  bool matchAndEmitInstruction(SMLoc IDLoc, unsigned &Opcode,
                               OperandVector &Operands, MCStreamer &Out,
                               uint64_t &ErrorInfo,
                               bool MatchingInlineAsm) override;
  /// The generic converter is not used: parseInstruction encodes.
  void convertToMapAndConstraints(unsigned Kind,
                                  const OperandVector &Operands) override {}
};

} // end anonymous namespace

/// Parse "<Prefix><number>" in \p Name. Return the number in \p N.
static bool parseNumbered(StringRef Name, StringRef Prefix, unsigned Max,
                          unsigned &N) {
  if (!Name.consume_front(Prefix) || Name.empty())
    return false;
  if (Name.getAsInteger(10, N))
    return false;
  return N <= Max;
}

bool IA64AsmParser::lookupRegister(StringRef Name, IA64Opnd::KindTy &Kind,
                                   unsigned &Num) {
  // Aliases of the conventions.
  std::optional<std::pair<IA64Opnd::KindTy, unsigned>> Alias =
      StringSwitch<std::optional<std::pair<IA64Opnd::KindTy, unsigned>>>(Name)
          .Case("gp", std::make_pair(IA64Opnd::GR, 1u))
          .Case("sp", std::make_pair(IA64Opnd::GR, 12u))
          .Case("tp", std::make_pair(IA64Opnd::GR, 13u))
          .Case("rp", std::make_pair(IA64Opnd::BR, 0u))
          .Default(std::nullopt);
  if (Alias) {
    Kind = Alias->first;
    Num = Alias->second;
    return true;
  }
  unsigned N;
  if (parseNumbered(Name, "r", 127, N)) {
    Kind = IA64Opnd::GR;
    Num = N;
    return true;
  }
  if (parseNumbered(Name, "f", 127, N)) {
    Kind = IA64Opnd::FR;
    Num = N;
    return true;
  }
  if (parseNumbered(Name, "p", 63, N)) {
    Kind = IA64Opnd::PR;
    Num = N;
    return true;
  }
  if (parseNumbered(Name, "b", 7, N)) {
    Kind = IA64Opnd::BR;
    Num = N;
    return true;
  }
  // The stacked registers by their frame names.
  if (parseNumbered(Name, "in", 95, N)) {
    Kind = IA64Opnd::GR;
    Num = 32 + N;
    return true;
  }
  if (parseNumbered(Name, "loc", 95, N)) {
    Kind = IA64Opnd::GR;
    Num = 32 + FrameIns + N;
    return true;
  }
  if (parseNumbered(Name, "out", 95, N)) {
    Kind = IA64Opnd::GR;
    Num = 32 + FrameIns + FrameLocals + N;
    return true;
  }
  if (Name.starts_with("ar.")) {
    std::optional<unsigned> AR =
        StringSwitch<std::optional<unsigned>>(Name.drop_front(3))
            .Case("rsc", 16u)
            .Case("bsp", 17u)
            .Case("bspstore", 18u)
            .Case("rnat", 19u)
            .Case("fcr", 21u)
            .Case("eflag", 24u)
            .Case("csd", 25u)
            .Case("ssd", 26u)
            .Case("cflg", 27u)
            .Case("fsr", 28u)
            .Case("fir", 29u)
            .Case("fdr", 30u)
            .Case("ccv", 32u)
            .Case("unat", 36u)
            .Case("fpsr", 40u)
            .Case("itc", 44u)
            .Case("ruc", 45u)
            .Case("pfs", 64u)
            .Case("lc", 65u)
            .Case("ec", 66u)
            .Default(std::nullopt);
    if (!AR && parseNumbered(Name, "ar.k", 7, N))
      AR = N;
    if (AR) {
      Kind = IA64Opnd::AR;
      Num = *AR;
      return true;
    }
  }
  if (Name.starts_with("cr.")) {
    std::optional<unsigned> CR =
        StringSwitch<std::optional<unsigned>>(Name.drop_front(3))
            .Case("dcr", 0u)
            .Case("itm", 1u)
            .Case("iva", 2u)
            .Case("pta", 8u)
            .Case("ipsr", 16u)
            .Case("isr", 17u)
            .Case("iip", 19u)
            .Case("ifa", 20u)
            .Case("itir", 21u)
            .Case("iipa", 22u)
            .Case("ifs", 23u)
            .Case("iim", 24u)
            .Case("iha", 25u)
            .Case("lid", 64u)
            .Case("ivr", 65u)
            .Case("tpr", 66u)
            .Case("eoi", 67u)
            .Case("irr0", 68u)
            .Case("irr1", 69u)
            .Case("irr2", 70u)
            .Case("irr3", 71u)
            .Case("itv", 72u)
            .Case("pmv", 73u)
            .Case("cmcv", 74u)
            .Case("lrr0", 80u)
            .Case("lrr1", 81u)
            .Default(std::nullopt);
    if (CR) {
      Kind = IA64Opnd::CR;
      Num = *CR;
      return true;
    }
  }
  return false;
}

bool IA64AsmParser::parseRegister(MCRegister &Reg, SMLoc &StartLoc,
                                  SMLoc &EndLoc) {
  if (!tryParseRegister(Reg, StartLoc, EndLoc).isSuccess())
    return Error(StartLoc, "invalid register name");
  return false;
}

ParseStatus IA64AsmParser::tryParseRegister(MCRegister &Reg, SMLoc &StartLoc,
                                            SMLoc &EndLoc) {
  const AsmToken &Tok = getParser().getTok();
  StartLoc = Tok.getLoc();
  EndLoc = Tok.getEndLoc();
  if (Tok.isNot(AsmToken::Identifier))
    return ParseStatus::NoMatch;
  IA64Opnd::KindTy Kind;
  unsigned Num;
  if (!lookupRegister(Tok.getString(), Kind, Num))
    return ParseStatus::NoMatch;
  // Only the general and branch registers have MC numbers that DWARF uses.
  switch (Kind) {
  case IA64Opnd::GR:
    Reg = MCRegister(IA64::r0 + Num);
    break;
  case IA64Opnd::FR:
    Reg = MCRegister(IA64::F0 + Num);
    break;
  default:
    return ParseStatus::NoMatch;
  }
  getParser().Lex();
  return ParseStatus::Success;
}

bool IA64AsmParser::parseIA64Expr(const MCExpr *&Res) {
  MCAsmParser &P = getParser();
  if (P.getTok().isNot(AsmToken::At))
    return P.parseExpression(Res);

  SMLoc Loc = P.getTok().getLoc();
  P.Lex(); // '@'
  if (P.getTok().isNot(AsmToken::Identifier))
    return Error(Loc, "expected a relocation specifier after '@'");
  StringRef Name = P.getTok().getString();
  uint16_t Spec = StringSwitch<uint16_t>(Name)
                      .Case("ltoff", S_LTOFF)
                      .Case("fptr", S_FPTR)
                      .Case("tprel", S_TPREL)
                      .Case("dtprel", S_DTPREL)
                      .Case("dtpmod", S_DTPMOD)
                      .Case("gprel", S_GPREL)
                      .Case("segrel", S_SEGREL)
                      .Case("secrel", S_SECREL)
                      .Default(S_None);
  if (Spec == S_None)
    return Error(Loc, "unknown relocation specifier '@" + Name + "'");
  P.Lex();
  if (P.parseToken(AsmToken::LParen, "expected '('"))
    return true;
  const MCExpr *Sub;
  if (parseIA64Expr(Sub))
    return true;
  if (P.parseToken(AsmToken::RParen, "expected ')'"))
    return true;

  // @ltoff(@fptr(x)) and the like are one specifier each.
  if (Spec == S_LTOFF)
    if (const auto *Inner = dyn_cast<MCSpecifierExpr>(Sub)) {
      uint16_t Nested;
      switch (Inner->getSpecifier()) {
      case S_FPTR:
        Nested = S_LTOFF_FPTR;
        break;
      case S_TPREL:
        Nested = S_LTOFF_TPREL;
        break;
      case S_DTPMOD:
        Nested = S_LTOFF_DTPMOD;
        break;
      case S_DTPREL:
        Nested = S_LTOFF_DTPREL;
        break;
      default:
        return Error(Loc, "this specifier cannot be in @ltoff");
      }
      Res = MCSpecifierExpr::create(Inner->getSubExpr(), Nested, getContext(),
                                    Loc);
      return false;
    }
  Res = MCSpecifierExpr::create(Sub, Spec, getContext(), Loc);
  return false;
}

/// True if identifier \p Tok had a '#' suffix in the source. The lexer
/// removes the '#' from the name, but the source text still has it after the
/// name.
static bool hasHashSuffix(const AsmToken &Tok) {
  StringRef Name = Tok.getString();
  return !Name.empty() && Name.end()[0] == '#';
}

bool IA64AsmParser::parseOperand(IA64Opnd &Op) {
  MCAsmParser &P = getParser();
  Op.Loc = P.getTok().getLoc();

  // [rN]
  if (P.getTok().is(AsmToken::LBrac)) {
    P.Lex();
    IA64Opnd::KindTy Kind;
    if (P.getTok().isNot(AsmToken::Identifier) ||
        !lookupRegister(P.getTok().getString(), Kind, Op.Num) ||
        Kind != IA64Opnd::GR)
      return Error(P.getTok().getLoc(), "expected a general register");
    P.Lex();
    if (P.parseToken(AsmToken::RBrac, "expected ']'"))
      return true;
    Op.Kind = IA64Opnd::Mem;
    return false;
  }

  // A mux1 permutation or a hint, such as @rev or @pause.
  if (P.getTok().is(AsmToken::At)) {
    const AsmToken &Next = P.getLexer().peekTok();
    if (Next.is(AsmToken::Identifier))
      for (StringRef Key :
           {"@brcst", "@mix", "@shuf", "@alt", "@rev", "@pause"})
        if (Key.drop_front() == Next.getString()) {
          Op.Kind = IA64Opnd::Key;
          Op.Name = Key;
          P.Lex();
          P.Lex();
          return false;
        }
  }

  // The FP classes of fclass, such as @qnan|@snan. The values are the class
  // bits of fclass, as GNU as gives them.
  auto ClassOf = [&](const AsmToken &T) -> std::optional<int64_t> {
    if (T.isNot(AsmToken::Identifier))
      return std::nullopt;
    return StringSwitch<std::optional<int64_t>>(T.getString())
        .Case("pos", 0x001)
        .Case("neg", 0x002)
        .Case("zero", 0x007)
        .Case("unorm", 0x00b)
        .Case("norm", 0x013)
        .Case("inf", 0x023)
        .Case("snan", 0x040)
        .Case("qnan", 0x080)
        .Case("nat", 0x100)
        .Default(std::nullopt);
  };
  if (P.getTok().is(AsmToken::At) && ClassOf(P.getLexer().peekTok())) {
    int64_t V = 0;
    while (true) {
      std::optional<int64_t> C;
      if (P.getTok().is(AsmToken::At) &&
          (C = ClassOf(P.getLexer().peekTok()))) {
        V |= *C;
        P.Lex();
        P.Lex();
      } else if (P.getTok().is(AsmToken::Integer)) {
        V |= P.getTok().getIntVal();
        P.Lex();
      } else {
        return Error(P.getTok().getLoc(), "expected an FP class");
      }
      if (P.getTok().isNot(AsmToken::Pipe))
        break;
      P.Lex();
    }
    Op.Kind = IA64Opnd::Expr;
    Op.Value = MCConstantExpr::create(V, getContext());
    return false;
  }

  // A name with a '#' suffix, such as f3#, is a symbol, not a register.
  if (P.getTok().is(AsmToken::Identifier) && !hasHashSuffix(P.getTok())) {
    StringRef Name = P.getTok().getString();
    // An entry of an indirect register file, such as rr[r3].
    if (is_contained({"rr", "dbr", "ibr", "pkr", "pmc", "pmd", "msr", "cpuid",
                      "dahr", "itr", "dtr"},
                     Name) &&
        P.getLexer().peekTok().is(AsmToken::LBrac)) {
      Op.Name = Name;
      P.Lex();
      P.Lex();
      IA64Opnd::KindTy Kind;
      if (P.getTok().isNot(AsmToken::Identifier) ||
          !lookupRegister(P.getTok().getString(), Kind, Op.Num) ||
          Kind != IA64Opnd::GR)
        return Error(P.getTok().getLoc(), "expected a general register");
      P.Lex();
      if (P.parseToken(AsmToken::RBrac, "expected ']'"))
        return true;
      Op.Kind = IA64Opnd::Ind;
      return false;
    }
    if (lookupRegister(Name, Op.Kind, Op.Num)) {
      P.Lex();
      return false;
    }
    if (Name == "pr" || Name == "pr.rot" || Name == "ip" || Name == "psr" ||
        Name == "psr.l" || Name == "psr.um") {
      Op.Kind = IA64Opnd::Key;
      Op.Name = Name;
      P.Lex();
      return false;
    }
  }

  Op.Kind = IA64Opnd::Expr;
  return parseIA64Expr(Op.Value);
}

/// True if \p Op can be the literal operand \p Name of a form.
static bool matchLiteral(const IA64Opnd &Op, StringRef Name) {
  // A number, such as the 1 of 'add r1 = r2, r3, 1'.
  int64_t Want, V;
  if (!Name.getAsInteger(10, Want))
    return Op.Kind == IA64Opnd::Expr && Op.Value->evaluateAsAbsolute(V) &&
           V == Want;
  if (Op.Kind == IA64Opnd::Key)
    return Op.Name == Name;
  if (Op.Kind == IA64Opnd::AR)
    return (Name == "ar.ccv" && Op.Num == 32) ||
           (Name == "ar.pfs" && Op.Num == 64) ||
           (Name == "ar.csd" && Op.Num == 25);
  // r0 of the parallel compares with zero.
  if (Op.Kind == IA64Opnd::GR)
    return Name == "r0" && Op.Num == 0;
  return false;
}

/// Return the indirect register file of the form operand \p Spec, such as
/// "pkr[r3]".
static IndFile indFileOf(StringRef Spec) {
  return StringSwitch<IndFile>(Spec.take_until([](char C) { return C == '['; }))
      .Case("rr", IndRR)
      .Case("dbr", IndDBR)
      .Case("ibr", IndIBR)
      .Case("pkr", IndPKR)
      .Case("pmc", IndPMC)
      .Case("pmd", IndPMD)
      .Case("msr", IndMSR)
      .Case("cpuid", IndCPUID)
      .Case("dahr", IndDAHR)
      .Case("itr", IndITR)
      .Default(IndDTR);
}

/// Return the resources that instruction \p Insn with operands \p Ops and
/// qualifying predicate \p QP reads and writes.
static DepInfo makeDepInfo(const AsmInsn &Insn, ArrayRef<IA64Opnd> Ops,
                           unsigned QP) {
  DepInfo D;
  D.QP = QP;
  // A load, store or lfetch with an increment writes its base register.
  // The increment is an immediate, or for loads and lfetch a register
  // after the address.
  bool IsLoad =
      Insn.Mnemonic.starts_with("ld") || Insn.Mnemonic.starts_with("lfetch");
  bool PostInc = false;
  for (auto [I, Spec] : enumerate(Insn.Ops))
    if (Spec.Kind == AsmOpKind::I9a || Spec.Kind == AsmOpKind::I9b ||
        (IsLoad && Spec.Kind == AsmOpKind::R2 && I > 0 &&
         Insn.Ops[I - 1].Kind == AsmOpKind::M3))
      PostInc = true;
  // The predicate mask of 'mov pr = r2, mask'.
  int64_t Mask = 0x1fffe;
  for (auto [Spec, Op] : zip_equal(Insn.Ops, Ops))
    if (Spec.Kind == AsmOpKind::Mask17 && Op.Value)
      (void)Op.Value->evaluateAsAbsolute(Mask);

  unsigned NumPDefs = 0;
  for (auto [I, SpecOp] : enumerate(zip_equal(Insn.Ops, Ops))) {
    auto [Spec, Op] = SpecOp;
    bool Def = I < Insn.NumDefs;
    auto Use = [&](ResClass C, unsigned N) {
      ResRef R = makeRes(C, N);
      Def ? D.write(R) : D.read(R);
    };
    switch (Spec.Kind) {
    case AsmOpKind::R1:
    case AsmOpKind::R2:
    case AsmOpKind::R3:
    case AsmOpKind::R3a:
      Use(ResClass::GR, Op.Num);
      break;
    case AsmOpKind::F1:
    case AsmOpKind::F2:
    case AsmOpKind::F3:
    case AsmOpKind::F4:
    case AsmOpKind::F23:
      Use(ResClass::FR, Op.Num);
      break;
    case AsmOpKind::P1:
    case AsmOpKind::P2:
      Use(ResClass::PR, Op.Num);
      if (Def)
        (NumPDefs++ ? D.P2 : D.P1) = Op.Num;
      break;
    case AsmOpKind::B1:
    case AsmOpKind::B2:
      Use(ResClass::BR, Op.Num);
      break;
    case AsmOpKind::ArM:
    case AsmOpKind::ArI:
      Use(ResClass::AR, Op.Num);
      break;
    case AsmOpKind::Cr3:
      Use(ResClass::CR, Op.Num);
      break;
    case AsmOpKind::M3:
      D.read(makeRes(ResClass::GR, Op.Num));
      if (PostInc)
        D.write(makeRes(ResClass::GR, Op.Num));
      break;
    case AsmOpKind::Ind3: {
      D.read(makeRes(ResClass::GR, Op.Num));
      IndFile F = indFileOf(Spec.Name);
      Use(ResClass::Ind, F);
      // The data registers depend on the control registers.
      if (F == IndPMD && !Def)
        D.read(makeRes(ResClass::Ind, IndPMC));
      break;
    }
    case AsmOpKind::Literal: {
      StringRef N = Spec.Name;
      if (N == "pr") {
        if (!Def) {
          for (unsigned P = 1; P != 64; ++P)
            D.read(makeRes(ResClass::PR, P));
          break;
        }
        for (unsigned P = 1; P != 16; ++P)
          if (Mask >> P & 1)
            D.write(makeRes(ResClass::PR, P));
        if (Mask >> 16 & 1)
          for (unsigned P = 16; P != 64; ++P)
            D.write(makeRes(ResClass::PR, P));
      } else if (N == "pr.rot") {
        for (unsigned P = 16; P != 64; ++P)
          Use(ResClass::PR, P);
      } else if (N == "ar.ccv") {
        Use(ResClass::AR, ARCCV);
      } else if (N == "ar.pfs") {
        Use(ResClass::AR, ARPFS);
      } else if (N == "ar.csd") {
        Use(ResClass::AR, ARCSD);
      } else if (N.starts_with("psr")) {
        Use(ResClass::PSR, 0);
      }
      break;
    }
    default:
      break;
    }
  }
  D.addImplicit(Insn.Mnemonic, Insn.Unit == UnitF);
  return D;
}

bool IA64AsmParser::encodeForm(const AsmInsn &Insn, ArrayRef<IA64Opnd> Ops,
                               unsigned NumDefs, unsigned QP, MCInst &Out) {
  if (Insn.Ops.size() != Ops.size() || Insn.NumDefs != NumDefs)
    return false;

  uint64_t Slot = Insn.Base | QP;
  uint64_t LSlot = 0;
  SmallVector<std::pair<unsigned, const MCExpr *>, 1> Fixups;

  for (auto [Spec, Op] : zip_equal(Insn.Ops, Ops)) {
    AsmOpKind K = Spec.Kind;
    if (K == AsmOpKind::Literal) {
      if (!matchLiteral(Op, Spec.Name))
        return false;
      continue;
    }
    if (K == AsmOpKind::Ind3) {
      if (Op.Kind != IA64Opnd::Ind || !Spec.Name.starts_with(Op.Name) ||
          Spec.Name[Op.Name.size()] != '[')
        return false;
      Slot |= field(Op.Num, 20, 7);
      continue;
    }
    if (isAsmRegKind(K)) {
      IA64Opnd::KindTy Want;
      switch (K) {
      case AsmOpKind::R1:
      case AsmOpKind::R2:
      case AsmOpKind::R3:
      case AsmOpKind::R3a:
        Want = IA64Opnd::GR;
        break;
      case AsmOpKind::F1:
      case AsmOpKind::F2:
      case AsmOpKind::F3:
      case AsmOpKind::F4:
      case AsmOpKind::F23:
        Want = IA64Opnd::FR;
        break;
      case AsmOpKind::P1:
      case AsmOpKind::P2:
        Want = IA64Opnd::PR;
        break;
      case AsmOpKind::B1:
      case AsmOpKind::B2:
        Want = IA64Opnd::BR;
        break;
      case AsmOpKind::M3:
        Want = IA64Opnd::Mem;
        break;
      case AsmOpKind::ArM:
      case AsmOpKind::ArI:
        Want = IA64Opnd::AR;
        break;
      default:
        Want = IA64Opnd::CR;
        break;
      }
      if (Op.Kind != Want)
        return false;
      if ((K == AsmOpKind::R3a && Op.Num > 3) ||
          (K == AsmOpKind::ArM && Op.Num >= 64) ||
          (K == AsmOpKind::ArI && Op.Num < 64))
        return false;
      Slot |= encodeAsmReg(K, Op.Num);
      continue;
    }

    // An immediate, a target or an expression.
    if (Op.Kind != IA64Opnd::Expr)
      return false;
    int64_t V;
    bool IsConst = Op.Value->evaluateAsAbsolute(V);
    if (K == AsmOpKind::Tgt21 || K == AsmOpKind::Tgt60 ||
        K == AsmOpKind::Tgt21m || K == AsmOpKind::Tgt21f) {
      Fixups.push_back({K == AsmOpKind::Tgt21    ? IA64::fixup_ia64_pcrel21b
                        : K == AsmOpKind::Tgt21m ? IA64::fixup_ia64_pcrel21m
                        : K == AsmOpKind::Tgt21f ? IA64::fixup_ia64_pcrel21f
                                                 : IA64::fixup_ia64_pcrel60b,
                        Op.Value});
      continue;
    }
    if (K == AsmOpKind::I62) {
      if (!IsConst || !isUInt<62>(uint64_t(V)))
        return false;
      Slot |= field(uint64_t(V), 6, 20) | field(uint64_t(V) >> 20, 36, 1);
      LSlot = (uint64_t(V) >> 21) & IA64::SlotMask;
      continue;
    }
    if (K == AsmOpKind::I64) {
      if (IsConst) {
        Slot |= encodeImm64X(uint64_t(V));
        LSlot = encodeImm64L(uint64_t(V));
      } else {
        Fixups.push_back({IA64::fixup_ia64_imm64, Op.Value});
      }
      continue;
    }
    if (!IsConst) {
      if (K == AsmOpKind::I14 || K == AsmOpKind::I22) {
        Fixups.push_back({K == AsmOpKind::I14 ? IA64::fixup_ia64_imm14
                                              : IA64::fixup_ia64_imm22,
                          Op.Value});
        continue;
      }
      return false;
    }
    uint64_t Bits;
    if (!encodeAsmImm(K, V, Bits))
      return false;
    Slot |= Bits;
  }

  // A call ends its bundle: it returns to the next bundle.
  bool IsBranch = Insn.Mnemonic.starts_with("br.call") ||
                  Insn.Mnemonic.starts_with("brl.call");
  Out.setOpcode(IA64::RAWSLOT);
  Out.addOperand(MCOperand::createImm(Insn.Unit));
  Out.addOperand(MCOperand::createImm(int64_t(Slot)));
  Out.addOperand(MCOperand::createImm(int64_t(LSlot)));
  // A loop branch is only allowed in slot 2 of a bundle.
  StringRef Mn = Insn.Mnemonic;
  bool LastSlot = Mn.starts_with("br.cloop") || Mn.starts_with("br.ctop") ||
                  Mn.starts_with("br.cexit") || Mn.starts_with("br.wtop") ||
                  Mn.starts_with("br.wexit");
  Out.addOperand(MCOperand::createImm(int64_t(IsBranch) | (LastSlot << 1)));
  for (auto [Kind, Expr] : Fixups) {
    Out.addOperand(MCOperand::createImm(Kind));
    Out.addOperand(MCOperand::createExpr(Expr));
  }
  return true;
}

bool IA64AsmParser::parseAlloc(SMLoc NameLoc, unsigned QP) {
  MCAsmParser &P = getParser();
  IA64Opnd Dst, PFS;
  if (parseOperand(Dst) || P.parseToken(AsmToken::Equal, "expected '='") ||
      parseOperand(PFS))
    return true;
  if (Dst.Kind != IA64Opnd::GR || !matchLiteral(PFS, "ar.pfs"))
    return Error(NameLoc, "expected 'alloc rN = ar.pfs, i, l, o, r'");
  int64_t V[4];
  for (int64_t &X : V)
    if (P.parseToken(AsmToken::Comma, "expected ','") ||
        P.parseAbsoluteExpression(X))
      return true;
  int64_t Ins = V[0], Locals = V[1], Outs = V[2], Rot = V[3];
  if (Ins < 0 || Locals < 0 || Outs < 0 || Ins + Locals + Outs > 96 ||
      Rot < 0 || Rot > Ins + Locals + Outs || (Rot & 7))
    return Error(NameLoc, "invalid frame size in alloc");
  FrameIns = Ins;
  FrameLocals = Locals;
  FrameOuts = Outs;
  uint64_t Slot = 0x02c00000000ULL | QP | field(Dst.Num, 6, 7) |
                  field(Ins + Locals + Outs, 13, 7) |
                  field(Ins + Locals, 20, 7) | field(Rot >> 3, 27, 4);
  MCInst Inst;
  Inst.setOpcode(IA64::RAWSLOT);
  Inst.addOperand(MCOperand::createImm(UnitM));
  Inst.addOperand(MCOperand::createImm(int64_t(Slot)));
  Inst.addOperand(MCOperand::createImm(0));
  Inst.addOperand(MCOperand::createImm(0));
  Pending = Inst;
  DepInfo D;
  D.QP = QP;
  D.Loc = NameLoc;
  D.write(makeRes(ResClass::GR, Dst.Num));
  D.read(makeRes(ResClass::AR, ARPFS));
  D.write(makeRes(ResClass::RSE, 0));
  D.addImplicit("alloc", false);
  PendingDep = std::move(D);
  return false;
}

bool IA64AsmParser::parseDataStatement(StringRef Name, SMLoc Loc,
                                       bool &Handled) {
  MCAsmParser &P = getParser();
  MCStreamer &S = P.getStreamer();
  Handled = true;
  StringRef Base = Name;
  bool Unaligned = Base.consume_back(".ua");

  unsigned Size = StringSwitch<unsigned>(Base)
                      .Case("data1", 1)
                      .Case("data2", 2)
                      .Case("data4", 4)
                      .Case("data8", 8)
                      .Default(0);
  if (Size) {
    if (!Unaligned && Size > 1)
      S.emitValueToAlignment(Align(Size));
    auto ParseOne = [&]() -> bool {
      const MCExpr *E;
      SMLoc ELoc = P.getTok().getLoc();
      if (parseIA64Expr(E))
        return true;
      S.emitValue(E, Size, ELoc);
      return false;
    };
    return P.parseMany(ParseOne);
  }

  unsigned RealSize =
      StringSwitch<unsigned>(Base).Case("real4", 4).Case("real8", 8).Default(0);
  if (RealSize) {
    if (!Unaligned)
      S.emitValueToAlignment(Align(RealSize));
    auto ParseOne = [&]() -> bool {
      bool Neg = parseOptionalToken(AsmToken::Minus);
      const AsmToken &Tok = P.getTok();
      APFloat F(RealSize == 4 ? APFloat::IEEEsingle() : APFloat::IEEEdouble());
      if (Tok.isNot(AsmToken::Real) && Tok.isNot(AsmToken::Integer))
        return Error(Tok.getLoc(), "expected a floating-point number");
      if (errorToBool(
              F.convertFromString(Tok.getString(), APFloat::rmNearestTiesToEven)
                  .takeError()))
        return Error(Tok.getLoc(), "invalid floating-point number");
      if (Neg)
        F.changeSign();
      P.Lex();
      S.emitIntValue(F.bitcastToAPInt().getZExtValue(), RealSize);
      return false;
    };
    return P.parseMany(ParseOne);
  }

  if (Base == "string" || Base == "stringz") {
    auto ParseOne = [&]() -> bool {
      std::string Data;
      if (P.getTok().isNot(AsmToken::String))
        return Error(P.getTok().getLoc(), "expected a string");
      if (P.parseEscapedString(Data))
        return true;
      S.emitBytes(Data);
      if (Base == "stringz")
        S.emitBytes(StringRef("\0", 1));
      return false;
    };
    return P.parseMany(ParseOne);
  }

  Handled = false;
  (void)Loc;
  return false;
}

void IA64AsmParser::eatStatement() { getParser().eatToEndOfStatement(); }

/// Return the mnemonic of the table that pseudo-op \p Name stands for, or
/// an empty string. Set \p SwapTargets if the two targets change places.
/// The pseudo-ops are:
///   br.<hints> and brl.<hints>: br.cond.<hints> and brl.cond.<hints>.
///   <rel>.andcm and <rel>.orcm: <inverse rel>.and and <inverse rel>.or.
///   <rel>.and.orcm p1, p2: <inverse rel>.or.andcm p2, p1.
/// For tbit and tnat, the targets always change places.
static std::string resolveAlias(StringRef Name, bool &SwapTargets) {
  SmallVector<StringRef, 4> Parts;
  Name.split(Parts, '.');
  StringRef Op = Parts[0];
  if (Op == "br" || Op == "brl")
    return (Op + ".cond" + Name.drop_front(Op.size())).str();

  if (Op != "cmp" && Op != "cmp4" && Op != "tbit" && Op != "tnat")
    return "";
  if (Parts.size() < 3)
    return "";
  StringRef Inverse = StringSwitch<StringRef>(Parts[1])
                          .Case("eq", "ne")
                          .Case("ne", "eq")
                          .Case("lt", "ge")
                          .Case("ge", "lt")
                          .Case("le", "gt")
                          .Case("gt", "le")
                          .Case("ltu", "geu")
                          .Case("geu", "ltu")
                          .Case("leu", "gtu")
                          .Case("gtu", "leu")
                          .Case("z", "nz")
                          .Case("nz", "z")
                          .Default("");
  if (Inverse.empty())
    return "";
  StringRef Type = Name.drop_front(Op.size() + Parts[1].size() + 2);
  StringRef NewType = StringSwitch<StringRef>(Type)
                          .Case("andcm", "and")
                          .Case("orcm", "or")
                          .Case("and.orcm", "or.andcm")
                          .Default("");
  if (NewType.empty())
    return "";
  // GNU as also swaps the targets of tbit and tnat. Both targets of and,
  // or, andcm and orcm get the same value, so their order does not matter.
  SwapTargets = Type == "and.orcm" || Op == "tbit" || Op == "tnat";
  return (Op + "." + Inverse + "." + NewType).str();
}

bool IA64AsmParser::parseInstruction(ParseInstructionInfo &Info, StringRef Name,
                                     SMLoc NameLoc, OperandVector &Operands) {
  MCAsmParser &P = getParser();
  Pending.reset();
  PendingDep.reset();
  PendingStop = false;
  StopBefore = false;
  Operands.push_back(std::make_unique<IA64Operand>(Name, NameLoc));

  // ';;' on its own.
  if (Name == ";;") {
    PendingStop = true;
    return false;
  }
  // Explicit bundles.
  if (Name == "{") {
    if (InBundle)
      return Error(NameLoc, "a bundle cannot be in a bundle");
    InBundle = true;
    getTS().emitBundleBegin();
    // A template directive can follow on the same line.
    if (P.getTok().is(AsmToken::Identifier) &&
        P.getTok().getString().starts_with(".")) {
      StringRef T = P.getTok().getString();
      for (const TemplateName &TN : TemplateNames)
        if (TN.Name == T) {
          getTS().emitBundleTemplate(TN.Code);
          P.Lex();
          return false;
        }
      return Error(P.getTok().getLoc(), "unknown bundle template");
    }
    return false;
  }
  if (Name == "}") {
    if (!InBundle)
      return Error(NameLoc, "'}' without '{'");
    InBundle = false;
    getTS().emitBundleEnd();
    if ((P.getTok().is(AsmToken::EndOfStatement) &&
         P.getTok().getString() == ";;") ||
        StopAtBundleEnd)
      PendingStop = true;
    StopAtBundleEnd = false;
    return false;
  }

  // A qualifying predicate: '(' pN ')' mnemonic.
  unsigned QP = 0;
  if (Name == "(") {
    IA64Opnd::KindTy Kind;
    unsigned N;
    if (P.getTok().isNot(AsmToken::Identifier) ||
        !lookupRegister(P.getTok().getString(), Kind, N) ||
        Kind != IA64Opnd::PR)
      return Error(P.getTok().getLoc(), "expected a predicate register");
    QP = N;
    P.Lex();
    if (P.parseToken(AsmToken::RParen, "expected ')'"))
      return true;
    if (P.getTok().isNot(AsmToken::Identifier))
      return Error(P.getTok().getLoc(), "expected an instruction");
    Name = P.getTok().getString();
    NameLoc = P.getTok().getLoc();
    P.Lex();
  }

  if (!QP) {
    bool Handled;
    if (parseDataStatement(Name, NameLoc, Handled))
      return true;
    if (Handled) {
      return false;
    }
  }

  if (Name == "alloc") {
    // alloc must be the first instruction of a group.
    StopBefore = true;
    if (parseAlloc(NameLoc, QP))
      return true;
  } else {
    ArrayRef<const AsmInsn *> Forms = lookupAsmInsns(Name);
    bool SwapTargets = false;
    if (Forms.empty()) {
      std::string Alias = resolveAlias(Name, SwapTargets);
      if (!Alias.empty())
        Forms = lookupAsmInsns(Alias);
    }
    if (Forms.empty())
      return Error(NameLoc, "unknown instruction '" + Name + "'");

    // targets '=' sources, or a list without '='.
    SmallVector<IA64Opnd, 6> Ops;
    unsigned NumDefs = 0;
    while (P.getTok().isNot(AsmToken::EndOfStatement)) {
      IA64Opnd Op;
      if (parseOperand(Op))
        return true;
      Ops.push_back(Op);
      if (P.getTok().is(AsmToken::Comma)) {
        P.Lex();
        continue;
      }
      if (P.getTok().is(AsmToken::Equal) && !NumDefs) {
        NumDefs = Ops.size();
        P.Lex();
        continue;
      }
      if (P.getTok().isNot(AsmToken::EndOfStatement))
        return Error(P.getTok().getLoc(), "unexpected token in operands");
    }

    if (SwapTargets) {
      if (NumDefs != 2)
        return Error(NameLoc, "invalid operands for '" + Name + "'");
      std::swap(Ops[0], Ops[1]);
    }

    MCInst Inst;
    const AsmInsn *Found = nullptr;
    for (const AsmInsn *Form : Forms)
      if (encodeForm(*Form, Ops, NumDefs, QP, Inst)) {
        Found = Form;
        break;
      }
    if (!Found)
      return Error(NameLoc, "invalid operands for '" + Name + "'");
    Pending = Inst;
    if (Mode != DVMode::None) {
      PendingDep = makeDepInfo(*Found, Ops, QP);
      PendingDep->Loc = NameLoc;
    }
  }

  if (P.getTok().is(AsmToken::EndOfStatement) && P.getTok().getString() == ";;")
    PendingStop = true;
  // These must be the last instruction of a group, so a stop follows them,
  // as GNU as does.
  // In an explicit bundle, the stop goes at the end of the bundle.
  if (Name == "srlz.i" || Name == "flushrs" || Name == "cover" ||
      Name == "clrrrb" || Name == "clrrrb.pr" || Name == "rfi") {
    if (InBundle)
      StopAtBundleEnd = true;
    else
      PendingStop = true;
  }
  // The TLB inserts and global purges must also be the last instruction of
  // a group. GNU as puts the stop right after them, also in an explicit
  // bundle.
  if (Name == "itc.i" || Name == "itc.d" || Name == "ptc.g" || Name == "ptc.ga")
    PendingStop = true;
  return false;
}

bool IA64AsmParser::matchAndEmitInstruction(SMLoc IDLoc, unsigned &Opcode,
                                            OperandVector &Operands,
                                            MCStreamer &Out,
                                            uint64_t &ErrorInfo,
                                            bool MatchingInlineAsm) {
  // The streamer ends a group at a label or data.
  unsigned Breaks = getTS().getGroupBreaks();
  if (Breaks != SeenBreaks) {
    SeenBreaks = Breaks;
    Deps.endGroup();
  }
  if (StopBefore) {
    emitStop(Out);
    StopBefore = false;
  }
  if (Pending) {
    checkDependencies(Out);
    Pending->setLoc(IDLoc);
    Opcode = Pending->getOpcode();
    Out.emitInstruction(*Pending, getSTI());
    Pending.reset();
  }
  if (PendingStop) {
    emitStop(Out);
    PendingStop = false;
  }
  return false;
}

/// Write a stop and end the group of the dependency tracker.
void IA64AsmParser::emitStop(MCStreamer &Out) {
  MCInst Stop;
  Stop.setOpcode(IA64::STOP);
  Out.emitInstruction(Stop, getSTI());
  Deps.endGroup();
}

/// Check the pending instruction against the open group: put a stop before
/// it (.auto) or give a warning (.explicit), then add it to the group.
void IA64AsmParser::checkDependencies(MCStreamer &Out) {
  if (!PendingDep || Mode == DVMode::None)
    return;
  if (std::optional<DepConflict> C = Deps.check(*PendingDep)) {
    // In an explicit bundle a stop can only go where the template has one.
    if (Mode == DVMode::Auto && !InBundle) {
      emitStop(Out);
    } else {
      Warning(PendingDep->Loc,
              "'" + PendingDep->Mnemonic + "' " +
                  (C->Predicated ? "may violate " : "violates ") +
                  (C->IsWAW ? "a WAW" : "a RAW") + " dependency on " +
                  resName(C->Res));
      getParser().Note(C->OtherLoc,
                       "the conflicting '" + C->OtherMnemonic + "' is here");
    }
  }
  Deps.add(*PendingDep);
  PendingDep.reset();
}

/// Parse the operands of .pred.rel and update the predicate relations.
bool IA64AsmParser::parsePredRel(StringRef D) {
  MCAsmParser &P = getParser();
  // .pred.rel "mutex", p1, p2, ... or .pred.rel.mutex p1, p2, ...
  StringRef Kind = D.drop_front(StringRef(".pred.rel").size());
  Kind.consume_front(".");
  if (Kind.empty()) {
    if (P.getTok().isNot(AsmToken::String))
      return Error(P.getTok().getLoc(), "expected a relation name");
    Kind = P.getTok().getStringContents();
    P.Lex();
    if (P.getTok().is(AsmToken::Comma))
      P.Lex();
  }
  if (Kind != "mutex" && Kind != "clear" && Kind != "imply")
    return Error(P.getTok().getLoc(), "unknown predicate relation");
  SmallVector<unsigned, 8> Preds;
  while (P.getTok().isNot(AsmToken::EndOfStatement)) {
    IA64Opnd::KindTy K;
    unsigned N;
    if (P.getTok().isNot(AsmToken::Identifier) ||
        !lookupRegister(P.getTok().getString(), K, N) || K != IA64Opnd::PR)
      return Error(P.getTok().getLoc(), "expected a predicate register");
    Preds.push_back(N);
    P.Lex();
    if (P.getTok().is(AsmToken::Comma))
      P.Lex();
  }
  if (Kind == "mutex")
    for (unsigned A : Preds)
      for (unsigned B : Preds)
        Deps.setMutex(A, B);
  else if (Kind == "clear")
    for (unsigned A : Preds)
      Deps.forget(A);
  return parseEOL();
}

ParseStatus IA64AsmParser::parseDirective(AsmToken DirectiveID) {
  StringRef D = DirectiveID.getString();
  MCAsmParser &P = getParser();

  // A bundle template after '{' on its own line.
  for (const TemplateName &TN : TemplateNames)
    if (TN.Name == D) {
      if (!InBundle)
        return Error(DirectiveID.getLoc(), "template outside a bundle");
      getTS().emitBundleTemplate(TN.Code);
      return ParseStatus::Success;
    }

  // .regstk ins, locals, outs, rotating: the frame of the names in/loc/out.
  if (D == ".regstk") {
    int64_t V[4];
    for (unsigned I = 0; I != 4; ++I)
      if ((I && P.parseToken(AsmToken::Comma, "expected ','")) ||
          P.parseAbsoluteExpression(V[I]))
        return ParseStatus::Failure;
    FrameIns = V[0];
    FrameLocals = V[1];
    FrameOuts = V[2];
    return ParseStatus::Success;
  }

  // The data directives also have a '.' form.
  if (D.starts_with(".data") || D.starts_with(".real") || D == ".string" ||
      D == ".stringz") {
    bool Handled;
    if (parseDataStatement(D.drop_front(), DirectiveID.getLoc(), Handled))
      return ParseStatus::Failure;
    if (Handled)
      return ParseStatus::Success;
  }

  ParseStatus Unwind = parseUnwindDirective(D, DirectiveID.getLoc());
  if (!Unwind.isNoMatch())
    return Unwind;

  // The predicate relations of the dependency checks.
  if (D.starts_with(".pred.rel"))
    return parsePredRel(D) ? ParseStatus::Failure : ParseStatus::Success;
  // The dependency modes.
  if (D == ".auto" || D == ".explicit" || D == ".default") {
    Mode = D == ".auto"       ? DVMode::Auto
           : D == ".explicit" ? DVMode::Explicit
                              : DVMode::Auto;
    return parseEOL() ? ParseStatus::Failure : ParseStatus::Success;
  }

  // Directives that do not change the object.
  if (StringSwitch<bool>(D)
          .Cases({".pred.safe_across_calls", ".psr", ".radix", ".mf", ".lsb"},
                 true)
          .Default(false)) {
    eatStatement();
    return ParseStatus::Success;
  }
  return ParseStatus::NoMatch;
}

ParseStatus IA64AsmParser::parseUnwindDirective(StringRef D, SMLoc Loc) {
  MCAsmParser &P = getParser();
  IA64TargetStreamer &TS = getTS();
  auto ParseCount = [&](int64_t &V, StringRef What) {
    SMLoc L = P.getTok().getLoc();
    if (P.parseAbsoluteExpression(V))
      return true;
    if (V < 0 || V > UINT32_MAX)
      return Error(L, What + " is out of range");
    return false;
  };

  if (D == ".proc" || D == ".endp") {
    // A list of names. The names of .proc are functions; .endp gives them a
    // size that ends at the .endp, as in GNU as.
    SmallVector<MCSymbol *, 2> Syms;
    if (P.getTok().isNot(AsmToken::EndOfStatement)) {
      do {
        StringRef Name;
        if (P.parseIdentifier(Name))
          return Error(P.getTok().getLoc(), "expected a procedure name");
        Syms.push_back(getContext().getOrCreateSymbol(Name));
      } while (parseOptionalToken(AsmToken::Comma));
    }
    if (parseEOL())
      return ParseStatus::Failure;
    MCStreamer &Out = getStreamer();
    if (D == ".proc") {
      if (Syms.empty())
        return Error(Loc, ".proc needs a procedure name");
      for (MCSymbol *Sym : Syms)
        Out.emitSymbolAttribute(Sym, MCSA_ELF_TypeFunction);
      ProcSyms.assign(Syms.begin(), Syms.end());
      TS.emitProc(Syms.front());
      return ParseStatus::Success;
    }
    if (Syms.empty())
      Syms.assign(ProcSyms.begin(), ProcSyms.end());
    TS.emitEndP(Syms.empty() ? nullptr : Syms.front());
    ProcSyms.clear();
    MCSymbol *End = nullptr;
    for (MCSymbol *Sym : Syms) {
      auto *ELFSym = static_cast<MCSymbolELF *>(Sym);
      if (!ELFSym->isDefined() || ELFSym->getSize())
        continue;
      if (!End) {
        End = getContext().createTempSymbol();
        Out.emitLabel(End);
      }
      MCContext &Ctx = getContext();
      Out.emitELFSize(ELFSym, MCBinaryExpr::createSub(
                                  MCSymbolRefExpr::create(End, Ctx),
                                  MCSymbolRefExpr::create(Sym, Ctx), Ctx));
    }
    return ParseStatus::Success;
  }
  if (D == ".prologue") {
    if (P.getTok().isNot(AsmToken::EndOfStatement))
      return Error(Loc, ".prologue with a mask and a register is not "
                        "supported");
    TS.emitPrologueDirective();
    return parseEOL();
  }
  if (D == ".body") {
    TS.emitBody();
    return parseEOL();
  }
  if (D == ".save") {
    StringRef Saved;
    SMLoc SavedLoc = P.getTok().getLoc();
    if (P.parseIdentifier(Saved))
      return Error(SavedLoc, "expected a register name");
    if (!IA64::parseUnwindSaved(Saved))
      return Error(SavedLoc, ".save of '" + Saved + "' is not supported");
    if (P.parseToken(AsmToken::Comma, "expected ','"))
      return ParseStatus::Failure;
    SMLoc RegLoc = P.getTok().getLoc();
    StringRef RegName;
    IA64Opnd::KindTy Kind;
    unsigned Num;
    if (P.parseIdentifier(RegName) || !lookupRegister(RegName, Kind, Num) ||
        Kind != IA64Opnd::GR)
      return Error(RegLoc, "expected a general register");
    if (parseEOL())
      return ParseStatus::Failure;
    TS.emitSave(Saved, "r" + std::to_string(Num));
    return ParseStatus::Success;
  }
  if (D == ".fframe") {
    int64_t Size;
    if (ParseCount(Size, "the frame size") || parseEOL())
      return ParseStatus::Failure;
    TS.emitFFrame(Size);
    return ParseStatus::Success;
  }
  if (D == ".restore") {
    StringRef Reg;
    SMLoc RegLoc = P.getTok().getLoc();
    if (P.parseIdentifier(Reg) || Reg != "sp")
      return Error(RegLoc, "expected 'sp'");
    int64_t ECount = 0;
    if (parseOptionalToken(AsmToken::Comma) &&
        ParseCount(ECount, "the epilogue count"))
      return ParseStatus::Failure;
    if (parseEOL())
      return ParseStatus::Failure;
    TS.emitRestoreSP(unsigned(ECount));
    return ParseStatus::Success;
  }
  if (D == ".label_state" || D == ".copy_state") {
    int64_t Label;
    if (ParseCount(Label, "the label") || parseEOL())
      return ParseStatus::Failure;
    if (D == ".label_state")
      TS.emitLabelState(unsigned(Label));
    else
      TS.emitCopyState(unsigned(Label));
    return ParseStatus::Success;
  }
  // A general register operand of an unwind directive, as "rN".
  auto ParseGR = [&](std::string &Reg) {
    SMLoc RegLoc = P.getTok().getLoc();
    StringRef RegName;
    IA64Opnd::KindTy Kind;
    unsigned Num;
    if (P.parseIdentifier(RegName) || !lookupRegister(RegName, Kind, Num) ||
        Kind != IA64Opnd::GR)
      return Error(RegLoc, "expected a general register");
    Reg = "r" + std::to_string(Num);
    return false;
  };
  if (D == ".vframe") {
    std::string Reg;
    if (ParseGR(Reg) || parseEOL())
      return ParseStatus::Failure;
    TS.emitVFrame(Reg);
    return ParseStatus::Success;
  }
  if (D == ".spillsp" || D == ".spillpsp") {
    std::string Reg;
    int64_t Offset;
    if (ParseGR(Reg) || P.parseToken(AsmToken::Comma, "expected ','") ||
        P.parseAbsoluteExpression(Offset) || parseEOL())
      return ParseStatus::Failure;
    TS.emitSpill(Reg, Offset, D == ".spillpsp");
    return ParseStatus::Success;
  }
  if (D == ".personality") {
    StringRef Name;
    if (P.parseIdentifier(Name))
      return Error(P.getTok().getLoc(), "expected a symbol name");
    if (parseEOL())
      return ParseStatus::Failure;
    TS.emitPersonality(getContext().getOrCreateSymbol(Name));
    return ParseStatus::Success;
  }
  if (D == ".handlerdata") {
    if (parseEOL())
      return ParseStatus::Failure;
    TS.emitHandlerData();
    return ParseStatus::Success;
  }
  // Unwind directives that this assembler does not write yet. Ignoring them
  // would give wrong unwind information.
  if (StringSwitch<bool>(D)
          .Cases({".savesp", ".savepsp", ".vframesp", ".vframepsp",
                  ".restorereg", ".spill", ".spillreg", ".unwabi",
                  ".unwentry", ".save.g", ".save.f", ".save.b", ".save.gf",
                  ".altrp"},
                 true)
          .Default(false))
    return Error(Loc,
                 "'" + D + "' is not supported by the integrated assembler");
  return ParseStatus::NoMatch;
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeIA64AsmParser() {
  RegisterMCAsmParser<IA64AsmParser> X(getTheIA64Target());
}
