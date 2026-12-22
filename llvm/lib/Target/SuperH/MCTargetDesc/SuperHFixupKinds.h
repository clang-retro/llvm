//===-- SuperHFixupKinds.h - SuperH fixup kinds -----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The SuperH fixups. All of them are PC-relative fields of a 16-bit
// instruction. The value of a fixup is the target minus the address of the
// instruction.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHFIXUPKINDS_H
#define LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHFIXUPKINDS_H

#include "llvm/MC/MCFixup.h"
#include "llvm/Support/MathExtras.h"

namespace llvm {
namespace SH {

enum Fixups {
  /// bt, bf, bt/s, bf/s: a signed 8-bit field, target = PC + 4 + disp * 2.
  /// The relocation is R_SH_DIR8WPN.
  fixup_sh_branch8 = FirstTargetFixupKind,
  /// bra, bsr: a signed 12-bit field, target = PC + 4 + disp * 2.
  /// The relocation is R_SH_IND12W.
  fixup_sh_branch12,
  /// mov.w @(disp,pc): an unsigned 8-bit field, target = PC + 4 + disp * 2.
  /// The relocation is R_SH_DIR8WPZ.
  fixup_sh_pcrel8w,
  /// mov.l @(disp,pc), mova: an unsigned 8-bit field,
  /// target = (PC & ~3) + 4 + disp * 4. The relocation is R_SH_DIR8WPL.
  fixup_sh_pcrel8l,
  /// pta, ptb, pt (SHmedia): a signed 16-bit field at bits 25-10 of the
  /// 32-bit word, target = PC + disp * 4. The relocation is R_SH_PT_16.
  fixup_sh_pt16,
  /// movi (SHmedia): a signed 16-bit field at bits 25-10. The relocation is
  /// R_SH_IMMS16, or R_SH_IMM_* for a part of a value ("(sym >> 16) &
  /// 65535").
  fixup_sh_imm16s,
  /// shori (SHmedia): an unsigned 16-bit field at bits 25-10. The
  /// relocation is R_SH_IMMU16 or R_SH_IMM_*.
  fixup_sh_imm16u,

  LastTargetFixupKind,
  NumTargetFixupKinds = LastTargetFixupKind - FirstTargetFixupKind
};

/// Return the field value of a PC-relative operand of kind \p Kind.
/// \p Offset is the target minus the address of the instruction, and
/// \p Address is the address of the instruction (only bits 0-1 are used).
/// Return false if the target is out of range or misaligned.
inline bool encodePCRel(unsigned Kind, int64_t Offset, uint64_t Address,
                        uint64_t &Field) {
  int64_t Disp;
  switch (Kind) {
  case fixup_sh_branch8:
  case fixup_sh_branch12:
  case fixup_sh_pcrel8w:
    if (Offset & 1)
      return false;
    Disp = (Offset - 4) / 2;
    break;
  case fixup_sh_pcrel8l:
    Disp = Offset + int64_t(Address & 3) - 4;
    if (Disp & 3)
      return false;
    Disp /= 4;
    break;
  case fixup_sh_pt16:
    // The low 2 bits of the offset are not in the field. GNU as also
    // ignores them: bit 0 of an SHmedia target is the mode bit.
    if (!isInt<18>(Offset))
      return false;
    Field = uint64_t(Offset >> 2) & 0xffff;
    return true;
  default:
    return false;
  }
  switch (Kind) {
  case fixup_sh_branch8:
    if (!isInt<8>(Disp))
      return false;
    Field = uint64_t(Disp) & 0xff;
    return true;
  case fixup_sh_branch12:
    if (!isInt<12>(Disp))
      return false;
    Field = uint64_t(Disp) & 0xfff;
    return true;
  default:
    if (!isUInt<8>(Disp))
      return false;
    Field = uint64_t(Disp);
    return true;
  }
}

/// Return the target minus the address of the instruction for the field
/// value \p Field of a PC-relative operand of kind \p Kind at \p Address.
inline int64_t decodePCRelOffset(unsigned Kind, uint64_t Field,
                                 uint64_t Address) {
  switch (Kind) {
  case fixup_sh_branch8:
    return 4 + 2 * int64_t(int8_t(Field));
  case fixup_sh_branch12:
    return 4 + 2 * SignExtend64<12>(Field);
  case fixup_sh_pcrel8w:
    return 4 + 2 * int64_t(Field);
  default:
    return 4 + 4 * int64_t(Field) - int64_t(Address & 3);
  }
}

} // namespace SH
} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHFIXUPKINDS_H
