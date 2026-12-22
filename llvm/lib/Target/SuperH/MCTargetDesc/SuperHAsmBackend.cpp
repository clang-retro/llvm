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
#include "SuperHMCTargetDesc.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCSymbol.h"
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
      {"fixup_sh_pt16", 0, 0, 0},
  };
  if (mc::isRelocation(Kind) || Kind < FirstTargetFixupKind)
    return MCAsmBackend::getFixupKindInfo(Kind);
  return Infos[Kind - FirstTargetFixupKind];
}

std::optional<bool> SuperHAsmBackend::evaluateFixup(const MCFragment &F,
                                                    MCFixup &Fixup,
                                                    MCValue &Target,
                                                    uint64_t &Value) {
  if (Fixup.getKind() < FirstTargetFixupKind)
    return std::nullopt;
  const MCSymbol *Add = Target.getAddSym();
  if (!Add || Target.getSubSym() || Target.getSpecifier() ||
      !Add->isDefined() || Add->isAbsolute() ||
      &Add->getSection() != F.getParent())
    return false;
  Value = Asm->getSymbolOffset(*Add) + Target.getConstant() -
          (Asm->getFragmentOffset(F) + Fixup.getOffset());
  return true;
}

void SuperHAsmBackend::applyFixup(const MCFragment &F, const MCFixup &Fixup,
                                  const MCValue &Target, uint8_t *Data,
                                  uint64_t Value, bool IsResolved) {
  // A specifier always needs a relocation: the linker finds the value.
  if (Target.getSpecifier())
    IsResolved = false;
  unsigned Kind = Fixup.getKind();
  // GNU as has no relocations for the PC-relative fields of instructions
  // in practice: the target must be in the same section.
  if (!IsResolved && Kind >= FirstTargetFixupKind) {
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
