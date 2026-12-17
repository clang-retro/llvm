//===-- SuperHMCAsmInfo.h - SuperH assembly properties ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHMCASMINFO_H
#define LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHMCASMINFO_H

#include "llvm/MC/MCAsmInfoELF.h"
#include "llvm/MC/MCExpr.h"

namespace llvm {
class Triple;

/// The properties of the GNU SuperH assembly syntax.
class SuperHMCAsmInfo : public MCAsmInfoELF {
public:
  /// Set the properties for the triple \p TT.
  SuperHMCAsmInfo(const Triple &TT, const MCTargetOptions &Options);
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
};
} // namespace SH

} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHMCASMINFO_H
