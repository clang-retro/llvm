//===-- IA64FixupKinds.h - IA-64 fixup kinds --------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Fixups in IA-64 instruction slots. The offset of such a fixup is the bundle
// address plus the slot number (0, 1 or 2), which is also the r_offset of its
// relocation. The value goes into immediate fields that are not contiguous,
// so the fixup kind names the instruction format.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64FIXUPKINDS_H
#define LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64FIXUPKINDS_H

#include "llvm/MC/MCFixup.h"

namespace llvm {
namespace IA64 {
enum Fixups {
  // imm14 of 'adds' (format A4).
  fixup_ia64_imm14 = FirstTargetFixupKind,
  // imm22 of 'addl' (format A5).
  fixup_ia64_imm22,
  // imm64 of 'movl' (format X2): the L slot and the X slot.
  fixup_ia64_imm64,
  // imm21 of an IP-relative branch (formats B1 and B3), in bundles.
  fixup_ia64_pcrel21b,
  // imm60 of 'brl' (formats X3 and X4), in bundles.
  fixup_ia64_pcrel60b,
  // imm21 of chk.s (formats I20, M20 and M21): bits 6-12, 20-32 and 36.
  fixup_ia64_pcrel21m,
  // imm21 of fchkf (format F14): bits 6-25 and 36.
  fixup_ia64_pcrel21f,

  LastTargetFixupKind,
  NumTargetFixupKinds = LastTargetFixupKind - FirstTargetFixupKind
};
} // namespace IA64
} // namespace llvm

#endif // LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64FIXUPKINDS_H
