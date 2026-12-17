//===-- AlphaAsmBackend.cpp - Alpha assembler back end ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file applies the fixups of Alpha instructions and data, and makes the
// object writer.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/AlphaFixupKinds.h"
#include "MCTargetDesc/AlphaMCTargetDesc.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/EndianStream.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/TargetParser/Triple.h"

using namespace llvm;

namespace {

/// The Alpha assembler back end. It writes COFF objects for Windows NT.
class AlphaAsmBackend : public MCAsmBackend {
  Triple TT;

public:
  explicit AlphaAsmBackend(const Triple &TT)
      : MCAsmBackend(llvm::endianness::little), TT(TT) {}

  /// Return the name and the bit field of a fixup kind.
  MCFixupKindInfo getFixupKindInfo(MCFixupKind Kind) const override;

  /// Record a relocation if the fixup is not resolved, then write the value
  /// into the instruction or the data.
  void applyFixup(const MCFragment &F, const MCFixup &Fixup,
                  const MCValue &Target, uint8_t *Data, uint64_t Value,
                  bool IsResolved) override;

  /// Write \p Count bytes of NOP instructions.
  bool writeNopData(raw_ostream &OS, uint64_t Count,
                    const MCSubtargetInfo *STI) const override;

  /// Make the object writer of the target format.
  std::unique_ptr<MCObjectTargetWriter>
  createObjectTargetWriter() const override;

private:
  /// Return the bits to put in the field of an instruction fixup, or
  /// report an error.
  uint32_t getInstFieldValue(const MCFixup &Fixup, uint64_t Value,
                             bool IsResolved) const;
};

} // namespace

MCFixupKindInfo AlphaAsmBackend::getFixupKindInfo(MCFixupKind Kind) const {
  // This table must be in the order of the fixups in AlphaFixupKinds.h.
  static const MCFixupKindInfo Infos[Alpha::NumTargetFixupKinds] = {
      // Name                 Offset Bits Flags
      {"fixup_Alpha_BRADDR", 0, 21, 0},
      {"fixup_Alpha_HINT", 0, 14, 0},
      {"fixup_Alpha_REFHI", 0, 16, 0},
      {"fixup_Alpha_REFLO", 0, 16, 0},
  };
  if (Kind < FirstTargetFixupKind)
    return MCAsmBackend::getFixupKindInfo(Kind);
  assert(unsigned(Kind - FirstTargetFixupKind) < Alpha::NumTargetFixupKinds &&
         "Invalid kind!");
  return Infos[Kind - FirstTargetFixupKind];
}

uint32_t AlphaAsmBackend::getInstFieldValue(const MCFixup &Fixup,
                                            uint64_t Value,
                                            bool IsResolved) const {
  int64_t SValue = static_cast<int64_t>(Value);
  switch (unsigned(Fixup.getKind())) {
  case Alpha::fixup_Alpha_BRADDR: {
    // A resolved branch is relative to the next instruction. An unresolved
    // branch keeps the addend in the field, in words.
    int64_t Disp = IsResolved ? SValue - 4 : SValue;
    if (Disp % 4 != 0)
      getContext().reportError(Fixup.getLoc(), "misaligned branch target");
    else if (!isInt<23>(Disp))
      getContext().reportError(Fixup.getLoc(), "branch target out of range");
    return static_cast<uint32_t>(Disp >> 2) & 0x1fffff;
  }
  case Alpha::fixup_Alpha_HINT:
    // The hint only helps the branch prediction, so it can wrap. The linker
    // writes the hint of an unresolved target.
    return IsResolved ? static_cast<uint32_t>((SValue - 4) >> 2) & 0x3fff : 0;
  case Alpha::fixup_Alpha_REFHI:
    // LDAH adds a signed 16-bit value that LDA or the load then adds to.
    // Adjust the high half for the sign of the low half.
    return static_cast<uint32_t>((SValue + 0x8000) >> 16) & 0xffff;
  case Alpha::fixup_Alpha_REFLO:
    return static_cast<uint32_t>(Value) & 0xffff;
  default:
    llvm_unreachable("Unknown Alpha fixup kind");
  }
}

void AlphaAsmBackend::applyFixup(const MCFragment &F, const MCFixup &Fixup,
                                 const MCValue &Target, uint8_t *Data,
                                 uint64_t Value, bool IsResolved) {
  maybeAddReloc(F, Fixup, Target, Value, IsResolved);

  MCFixupKind Kind = Fixup.getKind();
  if (mc::isRelocation(Kind))
    return;

  if (Kind < FirstTargetFixupKind) {
    // A data fixup: write the value in little-endian order.
    unsigned NumBytes = getFixupKindInfo(Kind).TargetSize / 8;
    for (unsigned I = 0; I != NumBytes; ++I)
      Data[I] |= static_cast<uint8_t>(Value >> (I * 8));
    return;
  }

  uint32_t Inst = support::endian::read32le(Data);
  Inst |= getInstFieldValue(Fixup, Value, IsResolved);
  support::endian::write32le(Data, Inst);
}

bool AlphaAsmBackend::writeNopData(raw_ostream &OS, uint64_t Count,
                                   const MCSubtargetInfo *STI) const {
  // Fill a partial word with zeros. The code never runs it.
  OS.write_zeros(Count % 4);
  // NOP is "bis zero, zero, zero".
  for (uint64_t I = 0; I != Count / 4; ++I)
    support::endian::write<uint32_t>(OS, 0x47FF041F, llvm::endianness::little);
  return true;
}

std::unique_ptr<MCObjectTargetWriter>
AlphaAsmBackend::createObjectTargetWriter() const {
  if (!TT.isOSBinFormatCOFF())
    reportFatalUsageError("the Alpha target writes only COFF objects; use a "
                          "Windows triple such as alpha-pc-windows-gnu");
  return createAlphaWinCOFFObjectWriter();
}

/// Make the Alpha assembler back end.
MCAsmBackend *llvm::createAlphaAsmBackend(const Target &T,
                                          const MCSubtargetInfo &STI,
                                          const MCRegisterInfo &MRI,
                                          const MCTargetOptions &Options) {
  return new AlphaAsmBackend(STI.getTargetTriple());
}
