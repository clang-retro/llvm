//===-- AlphaWinCOFFObjectWriter.cpp - Alpha COFF relocations ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file maps Alpha fixups to Windows NT COFF relocations. The generic
// COFF writer adds the IMAGE_REL_ALPHA_PAIR entry after each
// IMAGE_REL_ALPHA_REFHI.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/AlphaFixupKinds.h"
#include "MCTargetDesc/AlphaMCTargetDesc.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCValue.h"
#include "llvm/MC/MCWinCOFFObjectWriter.h"

using namespace llvm;

namespace {

/// Select the COFF relocation type of each Alpha fixup.
class AlphaWinCOFFObjectWriter : public MCWinCOFFObjectTargetWriter {
public:
  AlphaWinCOFFObjectWriter()
      : MCWinCOFFObjectTargetWriter(COFF::IMAGE_FILE_MACHINE_ALPHA) {}

  /// Return the IMAGE_REL_ALPHA_* type of \p Fixup.
  unsigned getRelocType(MCContext &Ctx, const MCValue &Target,
                        const MCFixup &Fixup, bool IsCrossSection,
                        const MCAsmBackend &MAB) const override;
};

} // namespace

unsigned AlphaWinCOFFObjectWriter::getRelocType(MCContext &Ctx,
                                                const MCValue &Target,
                                                const MCFixup &Fixup,
                                                bool IsCrossSection,
                                                const MCAsmBackend &MAB) const {
  bool ImgRel = Target.getSpecifier() == MCSymbolRefExpr::VK_COFF_IMGREL32;
  switch (unsigned(Fixup.getKind())) {
  case FK_Data_4:
    return ImgRel ? COFF::IMAGE_REL_ALPHA_REFLONGNB
                  : COFF::IMAGE_REL_ALPHA_REFLONG;
  case FK_Data_8:
    return COFF::IMAGE_REL_ALPHA_REFQUAD;
  case FK_SecRel_2:
    return COFF::IMAGE_REL_ALPHA_SECTION;
  case FK_SecRel_4:
    return COFF::IMAGE_REL_ALPHA_SECREL;
  case Alpha::fixup_Alpha_BRADDR:
    return COFF::IMAGE_REL_ALPHA_BRADDR;
  case Alpha::fixup_Alpha_HINT:
    return COFF::IMAGE_REL_ALPHA_HINT;
  case Alpha::fixup_Alpha_REFHI:
    return COFF::IMAGE_REL_ALPHA_REFHI;
  case Alpha::fixup_Alpha_REFLO:
    return COFF::IMAGE_REL_ALPHA_REFLO;
  default:
    Ctx.reportError(Fixup.getLoc(), "unsupported relocation type");
    return COFF::IMAGE_REL_ALPHA_ABSOLUTE;
  }
}

/// Make the writer of Alpha COFF relocations.
std::unique_ptr<MCObjectTargetWriter> llvm::createAlphaWinCOFFObjectWriter() {
  return std::make_unique<AlphaWinCOFFObjectWriter>();
}
