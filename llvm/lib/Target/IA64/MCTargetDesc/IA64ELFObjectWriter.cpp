//===-- IA64ELFObjectWriter.cpp - IA-64 ELF object writer -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The IA-64 ELF object writer selects the R_IA64_* relocation of a fixup from
// the fixup kind (the instruction format or the data size) and the
// relocation specifier (@ltoff, @fptr, @tprel, ...). The objects are 64-bit,
// little-endian and use RELA relocations, as GNU as makes them.
//
//===----------------------------------------------------------------------===//

#include "IA64FixupKinds.h"
#include "IA64MCAsmInfo.h"
#include "IA64MCTargetDesc.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCValue.h"

using namespace llvm;

namespace {

class IA64ELFObjectWriter : public MCELFObjectTargetWriter {
public:
  /// Make a writer of 64-bit RELA objects for EM_IA_64.
  IA64ELFObjectWriter(uint8_t OSABI)
      : MCELFObjectTargetWriter(/*Is64Bit=*/true, OSABI, ELF::EM_IA_64,
                                /*HasRelocationAddend=*/true) {}

protected:
  /// Select the relocation of \p Fixup.
  unsigned getRelocType(const MCFixup &Fixup, const MCValue &Target,
                        bool IsPCRel) const override;

  /// Keep the symbol of a relocation that refers to a function descriptor or
  /// a TLS offset: the linker needs the symbol, not a section and an offset.
  /// Other relocations, @ltoff included, can use the section symbol, as GNU
  /// as does.
  bool needsRelocateWithSymbol(const MCValue &Target,
                               unsigned Type) const override;
};

/// A relocation for each instruction format, in the order imm14, imm22,
/// imm64. Zero means that the format cannot hold the value.
struct InstRelocs {
  uint16_t Imm14, Imm22, Imm64;
};

/// The instruction relocations of specifier \p Spec.
InstRelocs getInstRelocs(uint16_t Spec) {
  switch (Spec) {
  case IA64::S_None:
    return {ELF::R_IA64_IMM14, ELF::R_IA64_IMM22, ELF::R_IA64_IMM64};
  case IA64::S_LTOFF:
    return {0, ELF::R_IA64_LTOFF22, ELF::R_IA64_LTOFF64I};
  case IA64::S_FPTR:
    return {0, 0, ELF::R_IA64_FPTR64I};
  case IA64::S_GPREL:
    return {0, ELF::R_IA64_GPREL22, ELF::R_IA64_GPREL64I};
  case IA64::S_TPREL:
    return {ELF::R_IA64_TPREL14, ELF::R_IA64_TPREL22, ELF::R_IA64_TPREL64I};
  case IA64::S_DTPREL:
    return {ELF::R_IA64_DTPREL14, ELF::R_IA64_DTPREL22, ELF::R_IA64_DTPREL64I};
  case IA64::S_LTOFF_FPTR:
    return {0, ELF::R_IA64_LTOFF_FPTR22, ELF::R_IA64_LTOFF_FPTR64I};
  case IA64::S_LTOFF_TPREL:
    return {0, ELF::R_IA64_LTOFF_TPREL22, 0};
  case IA64::S_LTOFF_DTPMOD:
    return {0, ELF::R_IA64_LTOFF_DTPMOD22, 0};
  case IA64::S_LTOFF_DTPREL:
    return {0, ELF::R_IA64_LTOFF_DTPREL22, 0};
  default:
    return {0, 0, 0};
  }
}

/// The data relocation of specifier \p Spec for a value of \p Size bytes,
/// or zero.
unsigned getDataReloc(uint16_t Spec, unsigned Size, bool IsPCRel) {
  bool Is8 = Size == 8;
  if (Size != 4 && Size != 8)
    return 0;
  if (IsPCRel)
    return Spec == IA64::S_None
               ? (Is8 ? ELF::R_IA64_PCREL64LSB : ELF::R_IA64_PCREL32LSB)
               : 0;
  switch (Spec) {
  case IA64::S_None:
    return Is8 ? ELF::R_IA64_DIR64LSB : ELF::R_IA64_DIR32LSB;
  case IA64::S_FPTR:
    return Is8 ? ELF::R_IA64_FPTR64LSB : ELF::R_IA64_FPTR32LSB;
  case IA64::S_GPREL:
    return Is8 ? ELF::R_IA64_GPREL64LSB : ELF::R_IA64_GPREL32LSB;
  case IA64::S_SEGREL:
    return Is8 ? ELF::R_IA64_SEGREL64LSB : ELF::R_IA64_SEGREL32LSB;
  case IA64::S_SECREL:
    return Is8 ? ELF::R_IA64_SECREL64LSB : ELF::R_IA64_SECREL32LSB;
  case IA64::S_LTOFF_FPTR:
    return Is8 ? ELF::R_IA64_LTOFF_FPTR64LSB : ELF::R_IA64_LTOFF_FPTR32LSB;
  case IA64::S_TPREL:
    return Is8 ? ELF::R_IA64_TPREL64LSB : 0;
  case IA64::S_DTPMOD:
    return Is8 ? ELF::R_IA64_DTPMOD64LSB : 0;
  case IA64::S_DTPREL:
    return Is8 ? ELF::R_IA64_DTPREL64LSB : ELF::R_IA64_DTPREL32LSB;
  default:
    return 0;
  }
}

} // end anonymous namespace

unsigned IA64ELFObjectWriter::getRelocType(const MCFixup &Fixup,
                                           const MCValue &Target,
                                           bool IsPCRel) const {
  uint16_t Spec = Target.getSpecifier();
  unsigned Kind = Fixup.getKind();
  unsigned Type = 0;

  switch (Kind) {
  case IA64::fixup_ia64_pcrel21b:
    Type = Spec == IA64::S_None ? ELF::R_IA64_PCREL21B : 0;
    break;
  case IA64::fixup_ia64_pcrel60b:
    Type = Spec == IA64::S_None ? ELF::R_IA64_PCREL60B : 0;
    break;
  case IA64::fixup_ia64_pcrel21m:
    Type = Spec == IA64::S_None ? ELF::R_IA64_PCREL21M : 0;
    break;
  case IA64::fixup_ia64_pcrel21f:
    Type = Spec == IA64::S_None ? ELF::R_IA64_PCREL21F : 0;
    break;
  case IA64::fixup_ia64_imm14:
    Type = getInstRelocs(Spec).Imm14;
    break;
  case IA64::fixup_ia64_imm22:
    Type = getInstRelocs(Spec).Imm22;
    break;
  case IA64::fixup_ia64_imm64:
    Type = getInstRelocs(Spec).Imm64;
    break;
  case FK_Data_4:
    Type = getDataReloc(Spec, 4, IsPCRel);
    break;
  case FK_Data_8:
    Type = getDataReloc(Spec, 8, IsPCRel);
    break;
  default:
    break;
  }

  if (Type == 0) {
    reportError(Fixup.getLoc(), "IA-64: no relocation for this expression");
    return ELF::R_IA64_NONE;
  }
  return Type;
}

bool IA64ELFObjectWriter::needsRelocateWithSymbol(const MCValue &Target,
                                                  unsigned Type) const {
  switch (Target.getSpecifier()) {
  case IA64::S_None:
  case IA64::S_LTOFF:
  case IA64::S_GPREL:
  case IA64::S_SEGREL:
  case IA64::S_SECREL:
    return false;
  default:
    return true;
  }
}

/// Make the IA-64 ELF object writer.
std::unique_ptr<MCObjectTargetWriter>
llvm::createIA64ELFObjectWriter(uint8_t OSABI) {
  return std::make_unique<IA64ELFObjectWriter>(OSABI);
}
