//===-- SuperHMCAsmInfo.h - SuperH assembly properties ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHMCASMINFO_H
#define LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHMCASMINFO_H

#include "llvm/MC/MCAsmInfoCOFF.h"
#include "llvm/MC/MCAsmInfoELF.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/TargetParser/Triple.h"

namespace llvm {

/// The properties of the GNU SuperH assembly syntax that are the same for
/// all object formats. \p Base is the MCAsmInfo class of the object format.
template <class Base> class SuperHMCAsmInfoBase : public Base {
protected:
  /// Set the common properties for the triple \p TT. \p Args go to the
  /// constructor of \p Base.
  template <class... ArgTs>
  SuperHMCAsmInfoBase(const Triple &TT, ArgTs &&...Args)
      : Base(std::forward<ArgTs>(Args)...) {
    this->IsLittleEndian = TT.isLittleEndian();
    this->CodePointerSize = 4;
    this->CalleeSaveStackSlotSize = 4;
    // GNU as uses "!" for comments on SuperH. "#" starts an immediate.
    this->CommentString = "!";
    // ".align N" aligns to 2**N bytes, as in GNU as.
    this->AlignmentIsInBytes = false;
    // ".word" is 16 bits on SuperH.
    this->Data16bitsDirective = "\t.word\t";
    this->Data32bitsDirective = "\t.long\t";
    this->Data64bitsDirective = nullptr;
    this->MinInstAlignment = 2;
    // An SH-2A instruction or an SHmedia instruction is 4 bytes.
    this->MaxInstLength = 4;
    this->SupportsDebugInformation = true;
  }
};

/// The properties of the GNU SuperH assembly syntax for ELF objects.
class SuperHMCAsmInfo : public SuperHMCAsmInfoBase<MCAsmInfoELF> {
public:
  /// Set the properties for the triple \p TT.
  SuperHMCAsmInfo(const Triple &TT, const MCTargetOptions &Options);
};

/// The properties of the SuperH assembly syntax for the COFF objects of
/// Windows CE.
class SuperHCOFFMCAsmInfo : public SuperHMCAsmInfoBase<MCAsmInfoGNUCOFF> {
public:
  /// Set the properties for the triple \p TT.
  SuperHCOFFMCAsmInfo(const Triple &TT, const MCTargetOptions &Options);
};

namespace SH {
/// The relocation specifiers: "sym@GOT" and so on.
enum Specifier : uint16_t {
  S_None,
  S_GOT = MCSymbolRefExpr::FirstTargetSpecifier,
  S_GOTOFF,
  S_PLT,
  S_GOTPC,
  S_TLSGD,
  S_TLSLDM,
  S_DTPOFF,
  S_GOTTPOFF,
  S_TPOFF,
  // The SH-5 SHmedia parts of a value for movi and shori:
  // "x & 65535", "(x >> 16) & 65535", "(x >> 32) & 65535" and
  // "(x >> 48) & 65535".
  S_IMM_LOW16,
  S_IMM_MEDLOW16,
  S_IMM_MEDHI16,
  S_IMM_HI16,
};

/// Return true if \p S selects a 16-bit part of an SHmedia value.
inline bool isImm16Specifier(uint16_t S) {
  return S >= S_IMM_LOW16 && S <= S_IMM_HI16;
}

/// Return the shift of the 16-bit part that \p S selects (0, 16, 32 or 48).
inline unsigned getImm16Shift(uint16_t S) { return (S - S_IMM_LOW16) * 16; }
} // namespace SH

} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHMCASMINFO_H
