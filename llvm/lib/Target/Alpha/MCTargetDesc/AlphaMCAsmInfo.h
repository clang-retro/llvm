//===-- AlphaMCAsmInfo.h - Alpha asm properties -----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file declares the assembly syntax properties of the Alpha target.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_ALPHA_MCTARGETDESC_ALPHAMCASMINFO_H
#define LLVM_LIB_TARGET_ALPHA_MCTARGETDESC_ALPHAMCASMINFO_H

#include "llvm/MC/MCAsmInfoCOFF.h"
#include "llvm/MC/MCAsmInfoELF.h"
#include <utility>

namespace llvm {
class MCSpecifierExpr;
class Triple;
class raw_ostream;

namespace Alpha {
/// The operators of an Alpha expression: %hi(x) and %lo(x).
using Specifier = uint16_t;
enum {
  S_None,
  /// The high 16 bits, adjusted for the sign of the low 16 bits.
  S_HI,
  /// The low 16 bits.
  S_LO,
};
} // namespace Alpha

/// Print an Alpha expression operator, such as %hi(sym).
void printAlphaSpecifierExpr(const MCAsmInfo &MAI, raw_ostream &OS,
                             const MCSpecifierExpr &Expr);

/// A mixin that adds the Alpha syntax properties to an object format's
/// MCAsmInfo. The COFF and the ELF variants share these properties.
template <class BaseAsmInfo> class AlphaMCAsmInfoMixin : public BaseAsmInfo {
protected:
  /// Construct the base, then set the Alpha properties. \p PointerSize is
  /// the size of a code pointer in bytes.
  template <class... ArgTs>
  AlphaMCAsmInfoMixin(unsigned PointerSize, ArgTs &&...Args)
      : BaseAsmInfo(std::forward<ArgTs>(Args)...) {
    this->CodePointerSize = PointerSize;
    this->CalleeSaveStackSlotSize = 8;
    this->CommentString = "#";
    this->InternalSymbolPrefix = ".L";
    this->MinInstAlignment = 4;
    this->SupportsDebugInformation = true;
    this->SpecifierExprPrintFn = printAlphaSpecifierExpr;
  }
};

/// The assembly syntax of Alpha COFF objects (Windows NT). Pointers are 32
/// bits.
class AlphaCOFFMCAsmInfo : public AlphaMCAsmInfoMixin<MCAsmInfoGNUCOFF> {
public:
  explicit AlphaCOFFMCAsmInfo(const MCTargetOptions &Options);
};

/// The assembly syntax of Alpha ELF objects. Only text output is supported.
class AlphaELFMCAsmInfo : public AlphaMCAsmInfoMixin<MCAsmInfoELF> {
public:
  AlphaELFMCAsmInfo(const Triple &TT, const MCTargetOptions &Options);
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_ALPHA_MCTARGETDESC_ALPHAMCASMINFO_H
