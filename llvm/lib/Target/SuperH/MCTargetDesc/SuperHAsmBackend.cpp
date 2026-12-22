//===-- SuperHAsmBackend.cpp - SuperH assembler backend -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The assembler backend puts resolved PC-relative values into the
// instruction fields, and writes nop instructions for code alignment.
//
//===----------------------------------------------------------------------===//

#include "SuperHFixupKinds.h"
#include "SuperHMCAsmInfo.h"
#include "SuperHMCTargetDesc.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCSymbolELF.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/EndianStream.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

namespace {
/// The part of the backend that is the same for all object formats. The
/// subclasses select the object writer.
class SuperHAsmBackend : public MCAsmBackend {
public:
  /// Make the backend for the byte order \p Endian.
  explicit SuperHAsmBackend(llvm::endianness Endian) : MCAsmBackend(Endian) {}

  /// Return the name and the PC-relative flag of a fixup kind.
  MCFixupKindInfo getFixupKindInfo(MCFixupKind Kind) const override;

  /// Resolve a PC-relative instruction field when its target is in the same
  /// section, also for a global symbol, as GNU as does.
  std::optional<bool> evaluateFixup(const MCFragment &F, MCFixup &Fixup,
                                    MCValue &Target, uint64_t &Value) override;

  /// Put a resolved value into its field, or record a relocation.
  void applyFixup(const MCFragment &F, const MCFixup &Fixup,
                  const MCValue &Target, uint8_t *Data, uint64_t Value,
                  bool IsResolved) override;

  /// Return true for movi with a symbol (it can become movi and shori) and
  /// for pta, ptb and pt (they can become movi, shori and ptrel).
  bool mayNeedRelaxation(unsigned Opcode, ArrayRef<MCOperand> Operands,
                         const MCSubtargetInfo &STI) const override;

  /// Return true if the movi value is not a constant from -32768 to 32767,
  /// or if the target of pta, ptb or pt is not in the same section.
  bool fixupNeedsRelaxationAdvanced(const MCFragment &F, const MCFixup &Fixup,
                                    const MCValue &Target, uint64_t Value,
                                    bool Resolved) const override;

  /// Change movi to SM_MOVI32 and pta, ptb or pt to SM_PTA_FAR_L or
  /// SM_PTA_FAR_U.
  void relaxInstruction(MCInst &Inst,
                        const MCSubtargetInfo &STI) const override;

  /// Write nop instructions (0x0009, or 0x6ff0fff0 in SHmedia code). An
  /// odd count gets one zero byte first.
  bool writeNopData(raw_ostream &OS, uint64_t Count,
                    const MCSubtargetInfo *STI) const override;
};

/// The backend of ELF objects (GNU tools).
class SuperHELFAsmBackend : public SuperHAsmBackend {
  uint8_t OSABI;

public:
  /// Make the backend for the byte order \p Endian and OS/ABI \p OSABI.
  SuperHELFAsmBackend(llvm::endianness Endian, uint8_t OSABI)
      : SuperHAsmBackend(Endian), OSABI(OSABI) {}

  /// Make the ELF object writer.
  std::unique_ptr<MCObjectTargetWriter>
  createObjectTargetWriter() const override {
    return createSuperHELFObjectWriter(OSABI);
  }
};

/// The backend of COFF objects (Windows CE).
class SuperHCOFFAsmBackend : public SuperHAsmBackend {
  uint16_t Machine;

public:
  /// Make the little-endian backend for the COFF machine type \p Machine.
  explicit SuperHCOFFAsmBackend(uint16_t Machine)
      : SuperHAsmBackend(llvm::endianness::little), Machine(Machine) {}

  /// Make the COFF object writer.
  std::unique_ptr<MCObjectTargetWriter>
  createObjectTargetWriter() const override {
    return createSuperHWinCOFFObjectWriter(Machine);
  }
};
} // end anonymous namespace

MCFixupKindInfo SuperHAsmBackend::getFixupKindInfo(MCFixupKind Kind) const {
  // The fields are not on byte boundaries, so applyFixup writes them and the
  // offset and size stay zero.
  static const MCFixupKindInfo Infos[SH::NumTargetFixupKinds] = {
      {"fixup_sh_branch8", 0, 0, 0}, {"fixup_sh_branch12", 0, 0, 0},
      {"fixup_sh_pcrel8w", 0, 0, 0}, {"fixup_sh_pcrel8l", 0, 0, 0},
      {"fixup_sh_pt16", 0, 0, 0},    {"fixup_sh_imm16s", 0, 0, 0},
      {"fixup_sh_imm16u", 0, 0, 0},
  };
  if (mc::isRelocation(Kind) || Kind < FirstTargetFixupKind)
    return MCAsmBackend::getFixupKindInfo(Kind);
  return Infos[Kind - FirstTargetFixupKind];
}

/// Return true if \p Sym is a local label in SHmedia code. GNU as adds 1 to
/// the address of such a label (bit 0 marks SHmedia code). For a global
/// label the linker adds 1, because the label has STO_SH5_ISA32.
static bool isLocalSHmediaLabel(const MCContext &Ctx, const MCSymbol *Sym) {
  if (!Ctx.isELF() || !Sym || !Sym->isDefined() || Sym->isAbsolute())
    return false;
  const auto *ESym = static_cast<const MCSymbolELF *>(Sym);
  return (ESym->getOther() & ELF::STO_SH5_ISA32) &&
         ESym->getBinding() == ELF::STB_LOCAL;
}

/// Return true for the fixups at bits 25-10 of movi and shori.
static bool isImm16Fixup(unsigned Kind) {
  return Kind == SH::fixup_sh_imm16s || Kind == SH::fixup_sh_imm16u;
}

std::optional<bool> SuperHAsmBackend::evaluateFixup(const MCFragment &F,
                                                    MCFixup &Fixup,
                                                    MCValue &Target,
                                                    uint64_t &Value) {
  const MCSymbol *Add = Target.getAddSym();
  int64_t Bias = isLocalSHmediaLabel(getContext(), Add) -
                 isLocalSHmediaLabel(getContext(), Target.getSubSym());
  if (Bias)
    Target = MCValue::get(Add, Target.getSubSym(), Target.getConstant() + Bias,
                          Target.getSpecifier());
  // The data fixups and movi and shori use the generic rules.
  if (Fixup.getKind() < FirstTargetFixupKind || isImm16Fixup(Fixup.getKind()))
    return std::nullopt;
  if (!Add || Target.getSubSym() || Target.getSpecifier() ||
      !Add->isDefined() || Add->isAbsolute() ||
      &Add->getSection() != F.getParent())
    return false;
  // GNU as resolves pta, ptb and pt only for a local symbol. For a global
  // symbol it makes movi, shori and ptrel with a relocation.
  if (Fixup.getKind() == SH::fixup_sh_pt16 && getContext().isELF() &&
      static_cast<const MCSymbolELF *>(Add)->getBinding() != ELF::STB_LOCAL)
    return false;
  Value = Asm->getSymbolOffset(*Add) + Target.getConstant() -
          (Asm->getFragmentOffset(F) + Fixup.getOffset());
  return true;
}

void SuperHAsmBackend::applyFixup(const MCFragment &F, const MCFixup &Fixup,
                                  const MCValue &Target, uint8_t *Data,
                                  uint64_t Value, bool IsResolved) {
  unsigned Kind = Fixup.getKind();
  // A GOT or TLS specifier always needs a relocation: the linker finds the
  // value. An SHmedia part of a constant needs no relocation.
  if (Target.getSpecifier() && !SH::isImm16Specifier(Target.getSpecifier()))
    IsResolved = false;
  // GNU as has no relocations for the PC-relative fields of SH-1 to SH-4
  // instructions in practice: the target must be in the same section.
  if (!IsResolved && Kind >= FirstTargetFixupKind && !isImm16Fixup(Kind)) {
    getContext().reportError(Fixup.getLoc(),
                             "the PC-relative target must be a label in the "
                             "same section");
    return;
  }
  maybeAddReloc(F, Fixup, Target, Value, IsResolved);
  // A data relocation keeps its addend in the field (see
  // SuperHELFObjectWriter::usesInPlaceAddend), so write the value that the
  // object writer left in Value.
  if (!IsResolved && Kind >= FirstTargetFixupKind)
    return;

  if (Kind < FirstTargetFixupKind) {
    // A data fixup.
    unsigned Size = getFixupKindInfo(Fixup.getKind()).TargetSize / 8;
    for (unsigned I = 0; I != Size; ++I) {
      unsigned Idx = Endian == llvm::endianness::little ? I : Size - 1 - I;
      Data[Idx] |= uint8_t(Value >> (I * 8));
    }
    return;
  }

  // movi and shori: the 16-bit part of the value that the specifier
  // selects, or the value if it fits.
  if (isImm16Fixup(Kind)) {
    uint16_t Spec = Target.getSpecifier();
    uint64_t Field;
    if (SH::isImm16Specifier(Spec)) {
      Field = (Value >> SH::getImm16Shift(Spec)) & 0xffff;
    } else if (Kind == SH::fixup_sh_imm16s ? isInt<16>(int64_t(Value))
                                           : isUInt<16>(Value)) {
      Field = Value & 0xffff;
    } else {
      getContext().reportError(Fixup.getLoc(),
                               "the value does not fit in 16 bits");
      return;
    }
    uint32_t Word = support::endian::read32(Data, Endian);
    support::endian::write32(Data, Word | uint32_t(Field << 10), Endian);
    return;
  }

  uint64_t Address = Asm->getFragmentOffset(F) + Fixup.getOffset();
  uint64_t Field = 0;
  if (!SH::encodePCRel(Kind, int64_t(Value), Address, Field)) {
    getContext().reportError(Fixup.getLoc(),
                             "the PC-relative target is out of range or "
                             "is not aligned");
    return;
  }
  // An SHmedia field is at bits 25-10 of the 32-bit word.
  if (Kind == SH::fixup_sh_pt16) {
    uint32_t Word = support::endian::read32(Data, Endian);
    support::endian::write32(Data, Word | uint32_t(Field << 10), Endian);
    return;
  }
  // The field is in the low bits of the 16-bit word.
  if (Endian == llvm::endianness::little) {
    Data[0] |= uint8_t(Field);
    Data[1] |= uint8_t(Field >> 8);
  } else {
    Data[1] |= uint8_t(Field);
    Data[0] |= uint8_t(Field >> 8);
  }
}

/// Return true for pta, ptb and pt with a PC-relative target.
static bool isSMPTA(unsigned Opcode) {
  switch (Opcode) {
  case SH::SM_PTA:
  case SH::SM_PTA_L:
  case SH::SM_PTA_U:
  case SH::SM_PTB:
  case SH::SM_PTB_L:
  case SH::SM_PTB_U:
  case SH::SM_PT:
  case SH::SM_PT_L:
  case SH::SM_PT_U:
    return true;
  default:
    return false;
  }
}

bool SuperHAsmBackend::mayNeedRelaxation(unsigned Opcode,
                                         ArrayRef<MCOperand> Operands,
                                         const MCSubtargetInfo &STI) const {
  // movi with a symbol and no specifier ("movi sym,r1"). "movi (sym >> 16)
  // & 65535,r1" stays one instruction.
  if (Opcode == SH::SM_MOVI) {
    const MCOperand &MO = Operands[1];
    return MO.isExpr() && !isa<MCSpecifierExpr>(MO.getExpr());
  }
  return isSMPTA(Opcode) && Operands[1].isExpr();
}

/// Return true if \p E uses a label or an undefined symbol, also through a
/// symbol defined with ".set".
static bool usesLabel(const MCExpr *E) {
  switch (E->getKind()) {
  case MCExpr::SymbolRef: {
    const MCSymbol &Sym = cast<MCSymbolRefExpr>(E)->getSymbol();
    if (Sym.isVariable())
      return usesLabel(Sym.getVariableValue());
    return !Sym.isAbsolute();
  }
  case MCExpr::Unary:
    return usesLabel(cast<MCUnaryExpr>(E)->getSubExpr());
  case MCExpr::Binary:
    return usesLabel(cast<MCBinaryExpr>(E)->getLHS()) ||
           usesLabel(cast<MCBinaryExpr>(E)->getRHS());
  case MCExpr::Specifier:
    return usesLabel(cast<MCSpecifierExpr>(E)->getSubExpr());
  default:
    return false;
  }
}

bool SuperHAsmBackend::fixupNeedsRelaxationAdvanced(const MCFragment &F,
                                                    const MCFixup &Fixup,
                                                    const MCValue &Target,
                                                    uint64_t Value,
                                                    bool Resolved) const {
  if (Fixup.getKind() == SH::fixup_sh_imm16s)
    // As in GNU as, one movi is enough only for a constant that fits. A
    // label or a difference of labels gets movi and shori, also if the
    // value fits.
    return !Resolved || !Target.isAbsolute() || usesLabel(Fixup.getValue()) ||
           !isInt<16>(int64_t(Value));
  if (Fixup.getKind() == SH::fixup_sh_pt16)
    return !Resolved;
  return false;
}

void SuperHAsmBackend::relaxInstruction(MCInst &Inst,
                                        const MCSubtargetInfo &STI) const {
  unsigned Opc = Inst.getOpcode();
  unsigned NewOpc;
  if (Opc == SH::SM_MOVI)
    NewOpc = SH::SM_MOVI32;
  else if (Opc == SH::SM_PTA_U || Opc == SH::SM_PTB_U || Opc == SH::SM_PT_U)
    NewOpc = SH::SM_PTA_FAR_U;
  else
    NewOpc = SH::SM_PTA_FAR_L;
  Inst.setOpcode(NewOpc);
}

bool SuperHAsmBackend::writeNopData(raw_ostream &OS, uint64_t Count,
                                    const MCSubtargetInfo *STI) const {
  // SHmedia code gets the SHmedia nop (0x6ff0fff0).
  if (STI && STI->hasFeature(SuperH::FeatureSHmedia) && Count % 4 == 0) {
    for (uint64_t I = 0; I != Count / 4; ++I)
      support::endian::write<uint32_t>(OS, 0x6ff0fff0, Endian);
    return true;
  }
  if (Count & 1)
    OS.write('\0');
  for (uint64_t I = 0; I != Count / 2; ++I)
    support::endian::write<uint16_t>(OS, 0x0009, Endian);
  return true;
}

MCAsmBackend *llvm::createSuperHAsmBackend(const Target &T,
                                           const MCSubtargetInfo &STI,
                                           const MCRegisterInfo &MRI,
                                           const MCTargetOptions &Options) {
  const Triple &TT = STI.getTargetTriple();
  if (TT.isOSBinFormatCOFF())
    return new SuperHCOFFAsmBackend(SuperH_MC::getCOFFMachine(STI));
  uint8_t OSABI = MCELFObjectTargetWriter::getOSABI(TT.getOS());
  return new SuperHELFAsmBackend(TT.isLittleEndian() ? llvm::endianness::little
                                                     : llvm::endianness::big,
                                 OSABI);
}
