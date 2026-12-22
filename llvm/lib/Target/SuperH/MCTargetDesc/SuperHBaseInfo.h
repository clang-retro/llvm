//===-- SuperHBaseInfo.h - SuperH definitions for MC and CodeGen -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Small definitions that the MC layer and code generation both use: the
// fields of TSFlags, and the flags of symbol operands.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHBASEINFO_H
#define LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHBASEINFO_H

#include "llvm/ADT/StringRef.h"
#include "llvm/MC/MCInstrDesc.h"

namespace llvm {
namespace SHII {

/// The fields of TSFlags. They agree with SHInst in SuperHInstrFormats.td.
enum {
  NoDelaySlotMask = 1 << 0,
  PrecisionShift = 1,
  PrecisionMask = 3 << PrecisionShift,
  SizeModeShift = 3,
  SizeModeMask = 3 << SizeModeShift,
  SHmediaMask = 1 << 5,
  ReusePrevMask = 1 << 6,
};

/// The FPSCR.PR value that an instruction needs.
enum Precision { PrecNone = 0, PrecSingle = 1, PrecDouble = 2 };

/// The FPSCR.SZ value that an instruction needs.
enum SizeMode { SizeNone = 0, SizeSingle = 1, SizePair = 2 };

/// Return true if the instruction cannot be in a delay slot.
inline bool isNoDelaySlot(const MCInstrDesc &Desc) {
  return Desc.TSFlags & NoDelaySlotMask;
}

/// Return the FPSCR.PR value that the instruction needs.
inline Precision getPrecision(const MCInstrDesc &Desc) {
  return Precision((Desc.TSFlags & PrecisionMask) >> PrecisionShift);
}

/// Return true for an SH-5 SHmedia instruction.
inline bool isSHmedia(const MCInstrDesc &Desc) {
  return Desc.TSFlags & SHmediaMask;
}

/// Return true if the SHmedia field at bits 15-10 copies bits 25-20.
inline bool isReusePrev(const MCInstrDesc &Desc) {
  return Desc.TSFlags & ReusePrevMask;
}

/// Return the FPSCR.SZ value that the instruction needs.
inline SizeMode getSizeMode(const MCInstrDesc &Desc) {
  return SizeMode((Desc.TSFlags & SizeModeMask) >> SizeModeShift);
}

/// Return the name of the SHmedia control register \p N (0 to 63) for
/// getcon and putcon, as GNU as gives it. Return an empty name if the
/// register has no name: it is "crN".
inline StringRef getSMCRegName(unsigned N) {
  static const char *const Names[64] = {
      "sr",    "ssr",   "pssr", nullptr,  "intevt", "expevt", "pexpevt",
      "tra",   "spc",   "pspc", "resvec", "vbr",    nullptr,  "tea",
      nullptr, nullptr, "dcr",  "kcr0",   "kcr1"};
  if (N == 62)
    return "ctc";
  if (N == 63)
    return "usr";
  return N < 64 && Names[N] ? StringRef(Names[N]) : StringRef();
}

/// The flags of symbol operands in machine instructions.
enum TOF {
  MO_NO_FLAG,
  MO_GOT,         ///< sym@GOT: the offset of the GOT entry from the GOT.
  MO_GOTOFF,      ///< sym@GOTOFF: the offset of the symbol from the GOT.
  MO_PLT,         ///< sym@PLT: the PLT entry.
  MO_GOTPC,       ///< sym@GOTPC: the GOT minus a code address.
  MO_TLSGD,       ///< sym@TLSGD: general dynamic TLS.
  MO_TLSLDM,      ///< sym@TLSLDM: local dynamic TLS, the module.
  MO_DTPOFF,      ///< sym@DTPOFF: local dynamic TLS, the offset.
  MO_GOTTPOFF,    ///< sym@GOTTPOFF: initial exec TLS.
  MO_TPOFF,       ///< sym@TPOFF: local exec TLS.
  MO_SM_LOW16,    ///< SHmedia shori: "sym & 65535".
  MO_SM_MEDLOW16, ///< SHmedia movi: "(sym >> 16) & 65535".
};

} // namespace SHII

namespace SHmedia {
/// The conditions of the SHmedia branch pseudo instructions (SM_BCC,
/// SM_BCCI). A "less than" is the opposite condition with the operands
/// swapped.
enum CondCode {
  CondEQ,  ///< beq, beqi
  CondNE,  ///< bne, bnei
  CondGT,  ///< bgt (signed)
  CondGE,  ///< bge (signed)
  CondGTU, ///< bgtu
  CondGEU, ///< bgeu
};
} // namespace SHmedia
} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHBASEINFO_H
