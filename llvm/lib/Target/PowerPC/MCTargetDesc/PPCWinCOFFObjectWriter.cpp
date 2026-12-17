//===- PPCWinCOFFObjectWriter.cpp - COFF writer for Windows NT on PowerPC -===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file maps the PowerPC fixups to the COFF relocation types of Windows NT
// on PowerPC (IMAGE_FILE_MACHINE_POWERPC, little-endian).
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/PPCFixupKinds.h"
#include "MCTargetDesc/PPCMCAsmInfo.h"
#include "MCTargetDesc/PPCMCTargetDesc.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCValue.h"
#include "llvm/MC/MCWinCOFFObjectWriter.h"

using namespace llvm;

namespace {

/// The COFF object writer for Windows NT on PowerPC.
class PPCWinCOFFObjectWriter : public MCWinCOFFObjectTargetWriter {
public:
  PPCWinCOFFObjectWriter()
      : MCWinCOFFObjectTargetWriter(COFF::IMAGE_FILE_MACHINE_POWERPC) {}

  unsigned getRelocType(MCContext &Ctx, const MCValue &Target,
                        const MCFixup &Fixup, bool IsCrossSection,
                        const MCAsmBackend &MAB) const override;
};

} // end anonymous namespace

/// Return the COFF relocation type for a fixup. A reference to a TOC entry
/// (sym@toc) becomes IMAGE_REL_PPC_TOCREL16 with the TOCDEFN flag, because the
/// compiler makes the TOC entries itself.
unsigned PPCWinCOFFObjectWriter::getRelocType(MCContext &Ctx,
                                              const MCValue &Target,
                                              const MCFixup &Fixup,
                                              bool IsCrossSection,
                                              const MCAsmBackend &MAB) const {
  unsigned Kind = Fixup.getKind();
  auto Spec = Target.getSpecifier();

  if (IsCrossSection) {
    Ctx.reportError(Fixup.getLoc(), "cannot represent this expression");
    return COFF::IMAGE_REL_PPC_ADDR32;
  }

  switch (Kind) {
  case FK_Data_4:
    if (Spec == MCSymbolRefExpr::VK_COFF_IMGREL32)
      return COFF::IMAGE_REL_PPC_ADDR32NB;
    if (Spec != PPC::S_None)
      break;
    return COFF::IMAGE_REL_PPC_ADDR32;
  case FK_SecRel_2:
    return COFF::IMAGE_REL_PPC_SECTION;
  case FK_SecRel_4:
    return COFF::IMAGE_REL_PPC_SECREL;
  case PPC::fixup_ppc_br24:
  case PPC::fixup_ppc_br24_notoc:
    return COFF::IMAGE_REL_PPC_REL24;
  case PPC::fixup_ppc_brcond14:
    return COFF::IMAGE_REL_PPC_REL14;
  case PPC::fixup_ppc_br24abs:
    return COFF::IMAGE_REL_PPC_ADDR24;
  case PPC::fixup_ppc_brcond14abs:
    return COFF::IMAGE_REL_PPC_ADDR14;
  case PPC::fixup_ppc_half16:
    switch (Spec) {
    case PPC::S_None:
      return COFF::IMAGE_REL_PPC_ADDR16;
    case PPC::S_LO:
      return COFF::IMAGE_REL_PPC_REFLO;
    case PPC::S_TOC:
      return COFF::IMAGE_REL_PPC_TOCREL16 | COFF::IMAGE_REL_PPC_TOCDEFN;
    default:
      break;
    }
    break;
  case PPC::fixup_ppc_half16ds:
    if (Spec == PPC::S_TOC)
      return COFF::IMAGE_REL_PPC_TOCREL14 | COFF::IMAGE_REL_PPC_TOCDEFN;
    break;
  default:
    break;
  }

  Ctx.reportError(Fixup.getLoc(),
                  "relocation is not supported for Windows NT on PowerPC");
  return COFF::IMAGE_REL_PPC_ADDR32;
}

/// Make the COFF object writer for Windows NT on PowerPC.
std::unique_ptr<MCObjectTargetWriter> llvm::createPPCWinCOFFObjectWriter() {
  return std::make_unique<PPCWinCOFFObjectWriter>();
}
