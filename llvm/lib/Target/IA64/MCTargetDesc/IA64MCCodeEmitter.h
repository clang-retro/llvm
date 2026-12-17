//===-- IA64MCCodeEmitter.h - IA-64 instruction encoder ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The IA-64 code emitter encodes one instruction into one 41-bit slot (two
// slots for movl and brl) and tells its execution unit. IA64ELFStreamer packs
// the slots into bundles and emits each bundle as a BUNDLE128 pseudo, which
// encodeInstruction writes as 16 bytes with its fixups.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64MCCODEEMITTER_H
#define LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64MCCODEEMITTER_H

#include "IA64Bundle.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/MC/MCCodeEmitter.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCRegister.h"

namespace llvm {

class MCContext;
class MCExpr;
class MCInstrInfo;
class MCRegisterInfo;

/// One encoded instruction, before it is put in a bundle.
struct IA64EncodedInst {
  /// The slot bits. For an L+X instruction, the X slot.
  uint64_t Slot = 0;
  /// The L slot of an L+X instruction.
  uint64_t LSlot = 0;
  IA64::UnitKind Unit = IA64::UnitA;
  /// True for a call: the streamer ends the bundle after it, because the
  /// call returns to the next bundle.
  bool IsBranch = false;
  /// True for a loop branch (br.cloop, br.ctop, br.cexit, br.wtop,
  /// br.wexit): it is only allowed in slot 2 of a bundle.
  bool LastSlot = false;
  /// Fixups. Their offsets are 0; the streamer sets the bundle and the slot.
  SmallVector<std::pair<const MCExpr *, MCFixupKind>, 1> Fixups;
};

class IA64MCCodeEmitter : public MCCodeEmitter {
  const MCRegisterInfo &MRI;
  MCContext &Ctx;
  /// The first output register (out0) of the frame of the last 'alloc'.
  /// The code generator names output registers out0-out7, as GNU as does;
  /// the encoder maps them to r(32 + inputs + locals + N).
  mutable unsigned OutBase = 32;

public:
  /// Make an encoder for the registers of \p MRI.
  IA64MCCodeEmitter(const MCRegisterInfo &MRI, MCContext &Ctx)
      : MRI(MRI), Ctx(Ctx) {}

  /// Encode \p MI into a slot (or an L+X slot pair).
  IA64EncodedInst encodeSlot(const MCInst &MI) const;

  /// Write a BUNDLE128 pseudo as 16 bytes and its fixups.
  void encodeInstruction(const MCInst &MI, SmallVectorImpl<char> &CB,
                         SmallVectorImpl<MCFixup> &Fixups,
                         const MCSubtargetInfo &STI) const override;

private:
  /// The 7-bit hardware number of register \p Reg, with out0-out7 mapped
  /// through the current frame.
  unsigned regNum(MCRegister Reg) const;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64MCCODEEMITTER_H
