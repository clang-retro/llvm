//===-- M68kMachObjectWriter.cpp - M68k Mach-O Writer ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// This file writes the relocations of 68k Mach-O object files, as used by
/// NeXTSTEP and OPENSTEP. 68k Mach-O uses the generic relocation types (the
/// same as i386): GENERIC_RELOC_VANILLA for an address or a PC-relative
/// displacement of 1, 2 or 4 bytes, and the scattered GENERIC_RELOC_SECTDIFF,
/// GENERIC_RELOC_LOCAL_SECTDIFF and GENERIC_RELOC_PAIR for differences and
/// for defined symbols plus an offset.
///
/// A 68k PC-relative field holds "target - address of the field", which is
/// what the M68k code emitter gives the fixup (it adds the bias for an 8-bit
/// displacement in the opcode word), so unlike i386 no bias is added here.
///
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/M68kFixupKinds.h"
#include "MCTargetDesc/M68kMCTargetDesc.h"
#include "llvm/BinaryFormat/MachO.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCAssembler.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCMachObjectWriter.h"
#include "llvm/MC/MCSectionMachO.h"
#include "llvm/MC/MCSymbolMachO.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/Format.h"

using namespace llvm;

namespace {
/// Writes the relocations of a 68k Mach-O object file.
class M68kMachObjectWriter : public MCMachObjectTargetWriter {
  /// Record a scattered relocation (by address).
  bool recordScatteredRelocation(MachObjectWriter *Writer,
                                 const MCAssembler &Asm,
                                 const MCFragment *Fragment,
                                 const MCFixup &Fixup, MCValue Target,
                                 unsigned Log2Size, uint64_t &FixedValue);

public:
  /// Make a writer for the given CPU subtype.
  M68kMachObjectWriter(uint32_t CPUSubtype)
      : MCMachObjectTargetWriter(/*Is64Bit=*/false, MachO::CPU_TYPE_MC680x0,
                                 CPUSubtype) {}

  /// Record the relocation for one fixup.
  void recordRelocation(MachObjectWriter *Writer, MCAssembler &Asm,
                        const MCFragment *Fragment, const MCFixup &Fixup,
                        MCValue Target, uint64_t &FixedValue) override;
};
} // namespace

/// Write a scattered relocation for a symbol difference, or for a defined
/// symbol plus an offset. Return false when the fixup offset does not fit in
/// the 24 bits of a scattered relocation and the caller must write a normal
/// one.
bool M68kMachObjectWriter::recordScatteredRelocation(
    MachObjectWriter *Writer, const MCAssembler &Asm,
    const MCFragment *Fragment, const MCFixup &Fixup, MCValue Target,
    unsigned Log2Size, uint64_t &FixedValue) {
  uint64_t OriginalFixedValue = FixedValue;
  uint32_t FixupOffset = Asm.getFragmentOffset(*Fragment) + Fixup.getOffset();
  unsigned IsPCRel = Fixup.isPCRel();
  unsigned Type = MachO::GENERIC_RELOC_VANILLA;

  auto *A = static_cast<const MCSymbolMachO *>(Target.getAddSym());
  if (!A->getFragment()) {
    reportError(Fixup.getLoc(),
                "symbol '" + A->getName() +
                    "' can not be undefined in a subtraction expression");
    return false;
  }

  uint32_t Value = Writer->getSymbolAddress(*A);
  uint64_t SecAddr = Writer->getSectionAddress(A->getFragment()->getParent());
  FixedValue += SecAddr;
  uint32_t Value2 = 0;

  if (const MCSymbol *SB = Target.getSubSym()) {
    if (!SB->getFragment()) {
      reportError(Fixup.getLoc(),
                  "symbol '" + SB->getName() +
                      "' can not be undefined in a subtraction expression");
      return false;
    }
    Type = A->isExternal() ? (unsigned)MachO::GENERIC_RELOC_SECTDIFF
                           : (unsigned)MachO::GENERIC_RELOC_LOCAL_SECTDIFF;
    Value2 = Writer->getSymbolAddress(*SB);
    FixedValue -= Writer->getSectionAddress(SB->getFragment()->getParent());
  }

  if (Type == MachO::GENERIC_RELOC_SECTDIFF ||
      Type == MachO::GENERIC_RELOC_LOCAL_SECTDIFF) {
    if (FixupOffset > 0xffffff) {
      char Buffer[32];
      format("0x%x", FixupOffset).snprint(Buffer, sizeof(Buffer));
      reportError(Fixup.getLoc(), Twine("Section too large, can't encode "
                                        "r_address (") +
                                      Buffer +
                                      ") into 24 bits of scattered "
                                      "relocation entry.");
      return false;
    }

    // Relocations are written out in reverse order, so the PAIR comes first.
    MachO::any_relocation_info MRE;
    MRE.r_word0 = ((0 << 0) | (MachO::GENERIC_RELOC_PAIR << 24) |
                   (Log2Size << 28) | (IsPCRel << 30) | MachO::R_SCATTERED);
    MRE.r_word1 = Value2;
    Writer->addRelocation(nullptr, Fragment->getParent(), MRE);
  } else if (FixupOffset > 0xffffff) {
    FixedValue = OriginalFixedValue;
    return false;
  }

  MachO::any_relocation_info MRE;
  MRE.r_word0 = ((FixupOffset << 0) | (Type << 24) | (Log2Size << 28) |
                 (IsPCRel << 30) | MachO::R_SCATTERED);
  MRE.r_word1 = Value;
  Writer->addRelocation(nullptr, Fragment->getParent(), MRE);
  return true;
}

/// Write the relocation of one fixup: a scattered relocation for a
/// difference or for a local symbol plus an offset, otherwise an external
/// relocation (by symbol) or a local one (by section).
void M68kMachObjectWriter::recordRelocation(MachObjectWriter *Writer,
                                            MCAssembler &Asm,
                                            const MCFragment *Fragment,
                                            const MCFixup &Fixup,
                                            MCValue Target,
                                            uint64_t &FixedValue) {
  unsigned IsPCRel = Fixup.isPCRel();
  unsigned Log2Size = getFixupKindLog2Size(Fixup.getKind());
  const MCSymbol *A = Target.getAddSym();

  if (Target.getSpecifier()) {
    reportError(Fixup.getLoc(),
                "68k Mach-O has no relocation for this symbol specifier");
    return;
  }

  if (Target.getSubSym()) {
    recordScatteredRelocation(Writer, Asm, Fragment, Fixup, Target, Log2Size,
                              FixedValue);
    return;
  }

  uint32_t Offset = Target.getConstant();
  if (Offset && A && !Writer->doesSymbolRequireExternRelocation(*A) &&
      recordScatteredRelocation(Writer, Asm, Fragment, Fixup, Target, Log2Size,
                                FixedValue))
    return;

  uint32_t FixupOffset = Asm.getFragmentOffset(*Fragment) + Fixup.getOffset();
  unsigned Index = 0;
  const MCSymbol *RelSymbol = nullptr;

  if (!Target.isAbsolute()) {
    assert(A && "Unknown symbol data");

    // Resolve constant variables.
    if (A->isVariable()) {
      MCValue Val;
      bool Relocatable =
          A->getVariableValue()->evaluateAsRelocatable(Val, &Asm);
      int64_t Res = Val.getConstant();
      bool IsAbs = Val.isAbsolute();
      if (Relocatable && Val.getAddSym() && Val.getSubSym()) {
        Res += Writer->getSymbolAddress(*Val.getAddSym()) -
               Writer->getSymbolAddress(*Val.getSubSym());
        IsAbs = true;
      }
      if (IsAbs) {
        FixedValue = Res;
        return;
      }
    }

    if (Writer->doesSymbolRequireExternRelocation(*A)) {
      RelSymbol = A;
      if (!A->isUndefined())
        FixedValue -= Asm.getSymbolOffset(*A);
    } else {
      // The index is the section ordinal (1-based).
      const MCSection &Sec = A->getSection();
      Index = Sec.getOrdinal() + 1;
      FixedValue += Writer->getSectionAddress(&Sec);
    }
    if (IsPCRel)
      FixedValue -= Writer->getSectionAddress(Fragment->getParent());
  }

  MachO::any_relocation_info MRE;
  MRE.r_word0 = FixupOffset;
  // The 68k is big-endian, so the bit fields of relocation_info are in the
  // opposite order: r_symbolnum is in the high 24 bits and r_type in the low
  // four (as on the PowerPC).
  MRE.r_word1 = (Index << 8) | (IsPCRel << 7) | (Log2Size << 5) |
                (MachO::GENERIC_RELOC_VANILLA << 0);
  Writer->addRelocation(RelSymbol, Fragment->getParent(), MRE);
}

/// Make the Mach-O relocation writer for 68k.
std::unique_ptr<MCObjectTargetWriter>
llvm::createM68kMachObjectWriter(uint32_t CPUSubtype) {
  return std::make_unique<M68kMachObjectWriter>(CPUSubtype);
}
