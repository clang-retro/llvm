//===-- SuperHWinCOFFObjectWriter.cpp - SuperH COFF writer ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The COFF writer of Windows CE selects the SuperH relocation for each
// fixup. COFF relocations keep the addend in the relocated field.
//
//===----------------------------------------------------------------------===//

#include "SuperHMCTargetDesc.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCValue.h"
#include "llvm/MC/MCWinCOFFObjectWriter.h"

using namespace llvm;

namespace {
class SuperHWinCOFFObjectWriter : public MCWinCOFFObjectTargetWriter {
public:
  /// Make the writer for the machine type \p Machine.
  explicit SuperHWinCOFFObjectWriter(uint16_t Machine)
      : MCWinCOFFObjectTargetWriter(Machine) {}

  /// Return the relocation type of a fixup that the assembler cannot
  /// resolve.
  unsigned getRelocType(MCContext &Ctx, const MCValue &Target,
                        const MCFixup &Fixup, bool IsCrossSection,
                        const MCAsmBackend &MAB) const override;
};
} // end anonymous namespace

unsigned SuperHWinCOFFObjectWriter::getRelocType(
    MCContext &Ctx, const MCValue &Target, const MCFixup &Fixup,
    bool IsCrossSection, const MCAsmBackend &MAB) const {
  if (Fixup.isPCRel()) {
    Ctx.reportError(Fixup.getLoc(), "unsupported PC-relative relocation");
    return COFF::IMAGE_REL_SH3_DIRECT32;
  }
  switch (Fixup.getKind()) {
  case FK_Data_4:
    if (Target.getSpecifier() == MCSymbolRefExpr::VK_COFF_IMGREL32)
      return COFF::IMAGE_REL_SH3_DIRECT32_NB;
    return COFF::IMAGE_REL_SH3_DIRECT32;
  case FK_Data_2:
    return COFF::IMAGE_REL_SH3_DIRECT16;
  case FK_SecRel_2:
    return COFF::IMAGE_REL_SH3_SECTION;
  case FK_SecRel_4:
    return COFF::IMAGE_REL_SH3_SECREL;
  default:
    Ctx.reportError(Fixup.getLoc(), "unsupported relocation type");
    return COFF::IMAGE_REL_SH3_DIRECT32;
  }
}

std::unique_ptr<MCObjectTargetWriter>
llvm::createSuperHWinCOFFObjectWriter(uint16_t Machine) {
  return std::make_unique<SuperHWinCOFFObjectWriter>(Machine);
}
