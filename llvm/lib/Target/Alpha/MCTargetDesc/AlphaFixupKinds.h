//===-- AlphaFixupKinds.h - Alpha fixup kinds -------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The fixups of Alpha instructions. Each fixup becomes one COFF relocation
// when the assembler cannot resolve it.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_ALPHA_MCTARGETDESC_ALPHAFIXUPKINDS_H
#define LLVM_LIB_TARGET_ALPHA_MCTARGETDESC_ALPHAFIXUPKINDS_H

#include "llvm/MC/MCFixup.h"

namespace llvm {
namespace Alpha {
enum Fixups {
  /// The 21-bit word displacement of a branch (IMAGE_REL_ALPHA_BRADDR).
  fixup_Alpha_BRADDR = FirstTargetFixupKind,
  /// The 14-bit hint of a jump (IMAGE_REL_ALPHA_HINT).
  fixup_Alpha_HINT,
  /// The high 16 bits of an address, for LDAH (IMAGE_REL_ALPHA_REFHI).
  fixup_Alpha_REFHI,
  /// The low 16 bits of an address, for LDA or a load or a store
  /// (IMAGE_REL_ALPHA_REFLO).
  fixup_Alpha_REFLO,

  LastTargetFixupKind,
  NumTargetFixupKinds = LastTargetFixupKind - FirstTargetFixupKind
};
} // namespace Alpha
} // namespace llvm

#endif // LLVM_LIB_TARGET_ALPHA_MCTARGETDESC_ALPHAFIXUPKINDS_H
