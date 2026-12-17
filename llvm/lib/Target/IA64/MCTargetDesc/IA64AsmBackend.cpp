//===-- IA64AsmBackend.cpp - IA-64 assembler backend ----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The IA-64 assembler backend applies fixups to instruction slots and writes
// no-op bundles for code alignment. A fixup in a slot has the offset
// bundle + slot, so the low four bits of its address give the slot.
//
//===----------------------------------------------------------------------===//

#include "IA64Bundle.h"
#include "IA64FixupKinds.h"
#include "IA64MCTargetDesc.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/EndianStream.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

namespace {

class IA64AsmBackend : public MCAsmBackend {
  uint8_t OSABI;

public:
  /// Make a little-endian backend for objects with OS/ABI \p OSABI.
  IA64AsmBackend(uint8_t OSABI)
      : MCAsmBackend(llvm::endianness::little), OSABI(OSABI) {}

  /// Return the name of a fixup kind. The bit fields are not contiguous, so
  /// applyFixup writes them and the offset and size stay zero.
  MCFixupKindInfo getFixupKindInfo(MCFixupKind Kind) const override;

  /// Put a resolved value into its slot, or record a relocation.
  void applyFixup(const MCFragment &F, const MCFixup &Fixup,
                  const MCValue &Target, uint8_t *Data, uint64_t Value,
                  bool IsResolved) override;

  /// Write MII bundles of three nops. Code is in 16-byte bundles, so a
  /// count that is not a multiple of 16 is an error.
  bool writeNopData(raw_ostream &OS, uint64_t Count,
                    const MCSubtargetInfo *STI) const override;

  /// Make the ELF object writer.
  std::unique_ptr<MCObjectTargetWriter>
  createObjectTargetWriter() const override {
    return createIA64ELFObjectWriter(OSABI);
  }
};

} // end anonymous namespace

MCFixupKindInfo IA64AsmBackend::getFixupKindInfo(MCFixupKind Kind) const {
  static const MCFixupKindInfo Infos[IA64::NumTargetFixupKinds] = {
      {"fixup_ia64_imm14", 0, 0, 0},    {"fixup_ia64_imm22", 0, 0, 0},
      {"fixup_ia64_imm64", 0, 0, 0},    {"fixup_ia64_pcrel21b", 0, 0, 0},
      {"fixup_ia64_pcrel60b", 0, 0, 0}, {"fixup_ia64_pcrel21m", 0, 0, 0},
      {"fixup_ia64_pcrel21f", 0, 0, 0},
  };
  if (mc::isRelocation(Kind) || Kind < FirstTargetFixupKind)
    return MCAsmBackend::getFixupKindInfo(Kind);
  return Infos[Kind - FirstTargetFixupKind];
}

void IA64AsmBackend::applyFixup(const MCFragment &F, const MCFixup &Fixup,
                                const MCValue &Target, uint8_t *Data,
                                uint64_t Value, bool IsResolved) {
  // A specifier always needs a relocation: the linker finds the value.
  if (Target.getSpecifier())
    IsResolved = false;
  maybeAddReloc(F, Fixup, Target, Value, IsResolved);
  if (!IsResolved)
    return;

  unsigned Kind = Fixup.getKind();
  if (Kind < FirstTargetFixupKind) {
    // A data fixup (data1 ... data8).
    unsigned Size = getFixupKindInfo(Fixup.getKind()).TargetSize / 8;
    for (unsigned I = 0; I != Size; ++I)
      Data[I] |= uint8_t(Value >> (I * 8));
    return;
  }

  unsigned Slot = (Asm->getFragmentOffset(F) + Fixup.getOffset()) & 15;
  uint8_t *Bundle = Data - Slot;
  MCContext &Ctx = getContext();

  switch (Kind) {
  case IA64::fixup_ia64_imm14:
    if (!isInt<14>(int64_t(Value)))
      Ctx.reportError(Fixup.getLoc(), "the value does not fit 14 bits");
    IA64::orSlot(Bundle, Slot, IA64::encodeImm14(int64_t(Value)));
    break;
  case IA64::fixup_ia64_imm22:
    if (!isInt<22>(int64_t(Value)))
      Ctx.reportError(Fixup.getLoc(), "the value does not fit 22 bits");
    IA64::orSlot(Bundle, Slot, IA64::encodeImm22(int64_t(Value)));
    break;
  case IA64::fixup_ia64_imm64:
    // The fixup is on the L slot (1); the X slot (2) holds the rest.
    IA64::orSlot(Bundle, 1, IA64::encodeImm64L(Value));
    IA64::orSlot(Bundle, 2, IA64::encodeImm64X(Value));
    break;
  case IA64::fixup_ia64_pcrel21b:
  case IA64::fixup_ia64_pcrel21m:
  case IA64::fixup_ia64_pcrel21f:
  case IA64::fixup_ia64_pcrel60b: {
    // Value is target - (bundle + slot). The displacement counts bundles
    // from the start of this bundle.
    int64_t Disp = int64_t(Value) + Slot;
    if (Disp & 15)
      Ctx.reportError(Fixup.getLoc(), "the branch target is not a bundle");
    Disp >>= 4;
    if (Kind != IA64::fixup_ia64_pcrel60b) {
      if (!isInt<21>(Disp))
        Ctx.reportError(Fixup.getLoc(), "the branch target is out of range");
      IA64::orSlot(
          Bundle, Slot,
          Kind == IA64::fixup_ia64_pcrel21m   ? IA64::encodeTarget21M(Disp)
          : Kind == IA64::fixup_ia64_pcrel21f ? IA64::encodeTarget21F(Disp)
                                              : IA64::encodeTarget21(Disp));
    } else {
      IA64::orSlot(Bundle, 1, IA64::encodeTarget60L(Disp));
      IA64::orSlot(Bundle, 2, IA64::encodeTarget60X(Disp));
    }
    break;
  }
  default:
    llvm_unreachable("unknown IA-64 fixup kind");
  }
}

bool IA64AsmBackend::writeNopData(raw_ostream &OS, uint64_t Count,
                                  const MCSubtargetInfo *STI) const {
  if (Count % 16)
    return false;
  uint8_t Bundle[16];
  IA64::writeBundle(Bundle, /*MII*/ 0, IA64::NopMIF, IA64::NopMIF,
                    IA64::NopMIF);
  for (uint64_t I = 0; I != Count / 16; ++I)
    OS.write(reinterpret_cast<const char *>(Bundle), 16);
  return true;
}

/// Make the backend. The OS/ABI byte comes from the triple.
MCAsmBackend *llvm::createIA64AsmBackend(const Target &T,
                                         const MCSubtargetInfo &STI,
                                         const MCRegisterInfo &MRI,
                                         const MCTargetOptions &Options) {
  uint8_t OSABI =
      MCELFObjectTargetWriter::getOSABI(STI.getTargetTriple().getOS());
  return new IA64AsmBackend(OSABI);
}
