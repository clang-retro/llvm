//===-- SuperHELFObjectWriter.cpp - SuperH ELF writer ---------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The ELF writer selects the SuperH relocation for each fixup. SuperH
// objects use RELA relocations, as GNU as makes them.
//
//===----------------------------------------------------------------------===//

#include "SuperHFixupKinds.h"
#include "SuperHMCAsmInfo.h"
#include "SuperHMCTargetDesc.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCSymbol.h"
#include "llvm/MC/MCValue.h"

using namespace llvm;

namespace {
class SuperHELFObjectWriter : public MCELFObjectTargetWriter {
public:
  /// Make the writer for 32-bit RELA objects with OS/ABI \p OSABI.
  explicit SuperHELFObjectWriter(uint8_t OSABI)
      : MCELFObjectTargetWriter(/*Is64Bit=*/false, OSABI, ELF::EM_SH,
                                /*HasRelocationAddend=*/true) {}

protected:
  /// Return the relocation type of a fixup that the assembler cannot
  /// resolve.
  unsigned getRelocType(const MCFixup &Fixup, const MCValue &Target,
                        bool IsPCRel) const override;

  /// Keep the symbol in relocations with a specifier, so that the linker
  /// finds its GOT or TLS entry.
  bool needsRelocateWithSymbol(const MCValue &Val,
                               unsigned Type) const override {
    return Val.getSpecifier() != SH::S_None;
  }

  /// The GNU linker reads the addend of the 32-bit relocations from the
  /// relocated field, and GNU as writes it there with r_addend zero. Do
  /// the same.
  bool usesInPlaceAddend(unsigned Type) const override {
    switch (Type) {
    case ELF::R_SH_DIR32:
    case ELF::R_SH_REL32:
    case ELF::R_SH_GOT32:
    case ELF::R_SH_PLT32:
    case ELF::R_SH_GOTOFF:
    case ELF::R_SH_GOTPC:
    case ELF::R_SH_TLS_GD_32:
    case ELF::R_SH_TLS_LD_32:
    case ELF::R_SH_TLS_LDO_32:
    case ELF::R_SH_TLS_IE_32:
    case ELF::R_SH_TLS_LE_32:
      return true;
    default:
      return false;
    }
  }
};
} // end anonymous namespace

unsigned SuperHELFObjectWriter::getRelocType(const MCFixup &Fixup,
                                             const MCValue &Target,
                                             bool IsPCRel) const {
  unsigned Kind = Fixup.getKind();
  switch (Kind) {
  case SH::fixup_sh_branch8:
    return ELF::R_SH_DIR8WPN;
  case SH::fixup_sh_branch12:
    return ELF::R_SH_IND12W;
  case SH::fixup_sh_pcrel8w:
    return ELF::R_SH_DIR8WPZ;
  case SH::fixup_sh_pcrel8l:
    return ELF::R_SH_DIR8WPL;
  default:
    break;
  }

  if (Kind != FK_Data_4) {
    getContext().reportError(Fixup.getLoc(),
                             "SuperH supports only 32-bit data relocations");
    return ELF::R_SH_NONE;
  }

  switch (Target.getSpecifier()) {
  case SH::S_None:
    // As in GNU as, a reference to _GLOBAL_OFFSET_TABLE_ is the GOT minus
    // the place.
    if (Target.getAddSym() &&
        Target.getAddSym()->getName() == "_GLOBAL_OFFSET_TABLE_")
      return ELF::R_SH_GOTPC;
    return IsPCRel ? ELF::R_SH_REL32 : ELF::R_SH_DIR32;
  case SH::S_GOT:
    return ELF::R_SH_GOT32;
  case SH::S_GOTOFF:
    return ELF::R_SH_GOTOFF;
  case SH::S_PLT:
    return ELF::R_SH_PLT32;
  case SH::S_GOTPC:
    return ELF::R_SH_GOTPC;
  case SH::S_TLSGD:
    return ELF::R_SH_TLS_GD_32;
  case SH::S_TLSLDM:
    return ELF::R_SH_TLS_LD_32;
  case SH::S_DTPOFF:
    return ELF::R_SH_TLS_LDO_32;
  case SH::S_GOTTPOFF:
    return ELF::R_SH_TLS_IE_32;
  case SH::S_TPOFF:
    return ELF::R_SH_TLS_LE_32;
  default:
    getContext().reportError(Fixup.getLoc(), "invalid relocation specifier");
    return ELF::R_SH_NONE;
  }
}

std::unique_ptr<MCObjectTargetWriter>
llvm::createSuperHELFObjectWriter(uint8_t OSABI) {
  return std::make_unique<SuperHELFObjectWriter>(OSABI);
}
