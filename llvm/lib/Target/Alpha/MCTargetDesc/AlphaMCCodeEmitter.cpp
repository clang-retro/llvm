//===-- AlphaMCCodeEmitter.cpp - Alpha instruction encoder ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file encodes Alpha instructions. Each instruction is one little-endian
// 32-bit word.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/AlphaFixupKinds.h"
#include "MCTargetDesc/AlphaMCAsmInfo.h"
#include "MCTargetDesc/AlphaMCTargetDesc.h"
#include "llvm/MC/MCCodeEmitter.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCFixup.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/Support/EndianStream.h"

using namespace llvm;

#define DEBUG_TYPE "mccodeemitter"

namespace {

/// Encode Alpha instructions and record their fixups.
class AlphaMCCodeEmitter : public MCCodeEmitter {
  MCContext &Ctx;

public:
  AlphaMCCodeEmitter(const MCInstrInfo &, MCContext &Ctx) : Ctx(Ctx) {}

  /// Write the 32-bit encoding of \p MI to \p CB.
  void encodeInstruction(const MCInst &MI, SmallVectorImpl<char> &CB,
                         SmallVectorImpl<MCFixup> &Fixups,
                         const MCSubtargetInfo &STI) const override;

  /// Return the encoding of \p MI without its fixups (TableGen'erated).
  uint64_t getBinaryCodeForInstr(const MCInst &MI,
                                 SmallVectorImpl<MCFixup> &Fixups,
                                 const MCSubtargetInfo &STI) const;

  /// Return the encoding of a register or an immediate operand.
  uint64_t getMachineOpValue(const MCInst &MI, const MCOperand &MO,
                             SmallVectorImpl<MCFixup> &Fixups,
                             const MCSubtargetInfo &STI) const;

  /// Return the 16-bit displacement of a memory instruction. An expression
  /// with %hi or %lo records a REFHI or a REFLO fixup.
  uint64_t getDispOpValue(const MCInst &MI, unsigned OpNo,
                          SmallVectorImpl<MCFixup> &Fixups,
                          const MCSubtargetInfo &STI) const;

  /// Return the 21-bit word displacement of a branch. A label records a
  /// BRADDR fixup.
  uint64_t getBranchTargetOpValue(const MCInst &MI, unsigned OpNo,
                                  SmallVectorImpl<MCFixup> &Fixups,
                                  const MCSubtargetInfo &STI) const;

  /// Return the 14-bit hint of a jump. A label records a HINT fixup.
  uint64_t getHintOpValue(const MCInst &MI, unsigned OpNo,
                          SmallVectorImpl<MCFixup> &Fixups,
                          const MCSubtargetInfo &STI) const;

private:
  /// Return the immediate of \p MO, or record a fixup of \p Kind for its
  /// expression and return 0.
  uint64_t getImmOrFixup(const MCOperand &MO, MCFixupKind Kind, bool PCRel,
                         SmallVectorImpl<MCFixup> &Fixups) const;
};

} // namespace

void AlphaMCCodeEmitter::encodeInstruction(const MCInst &MI,
                                           SmallVectorImpl<char> &CB,
                                           SmallVectorImpl<MCFixup> &Fixups,
                                           const MCSubtargetInfo &STI) const {
  uint32_t Bits = getBinaryCodeForInstr(MI, Fixups, STI);
  support::endian::write<uint32_t>(CB, Bits, llvm::endianness::little);
}

uint64_t
AlphaMCCodeEmitter::getMachineOpValue(const MCInst &MI, const MCOperand &MO,
                                      SmallVectorImpl<MCFixup> &Fixups,
                                      const MCSubtargetInfo &STI) const {
  if (MO.isReg())
    return Ctx.getRegisterInfo()->getEncodingValue(MO.getReg());
  if (MO.isImm())
    return static_cast<uint64_t>(MO.getImm());
  Ctx.reportError(MI.getLoc(), "expression is not allowed in this operand");
  return 0;
}

uint64_t
AlphaMCCodeEmitter::getImmOrFixup(const MCOperand &MO, MCFixupKind Kind,
                                  bool PCRel,
                                  SmallVectorImpl<MCFixup> &Fixups) const {
  if (MO.isImm())
    return static_cast<uint64_t>(MO.getImm());
  assert(MO.isExpr() && "Expected an immediate or an expression");
  Fixups.push_back(MCFixup::create(0, MO.getExpr(), Kind, PCRel));
  return 0;
}

uint64_t AlphaMCCodeEmitter::getDispOpValue(const MCInst &MI, unsigned OpNo,
                                            SmallVectorImpl<MCFixup> &Fixups,
                                            const MCSubtargetInfo &STI) const {
  const MCOperand &MO = MI.getOperand(OpNo);
  if (MO.isImm())
    return static_cast<uint64_t>(MO.getImm()) & 0xffff;

  const MCExpr *Expr = MO.getExpr();
  int64_t Value;
  if (Expr->evaluateAsAbsolute(Value))
    return static_cast<uint64_t>(Value) & 0xffff;

  const auto *SE = dyn_cast<MCSpecifierExpr>(Expr);
  if (!SE || (SE->getSpecifier() != Alpha::S_HI &&
              SE->getSpecifier() != Alpha::S_LO)) {
    Ctx.reportError(MI.getLoc(),
                    "a symbolic displacement must use %hi() or %lo()");
    return 0;
  }
  MCFixupKind Kind = SE->getSpecifier() == Alpha::S_HI
                         ? MCFixupKind(Alpha::fixup_Alpha_REFHI)
                         : MCFixupKind(Alpha::fixup_Alpha_REFLO);
  Fixups.push_back(MCFixup::create(0, Expr, Kind));
  return 0;
}

uint64_t
AlphaMCCodeEmitter::getBranchTargetOpValue(const MCInst &MI, unsigned OpNo,
                                           SmallVectorImpl<MCFixup> &Fixups,
                                           const MCSubtargetInfo &STI) const {
  return getImmOrFixup(MI.getOperand(OpNo),
                       MCFixupKind(Alpha::fixup_Alpha_BRADDR),
                       /*PCRel=*/true, Fixups) &
         0x1fffff;
}

uint64_t AlphaMCCodeEmitter::getHintOpValue(const MCInst &MI, unsigned OpNo,
                                            SmallVectorImpl<MCFixup> &Fixups,
                                            const MCSubtargetInfo &STI) const {
  return getImmOrFixup(MI.getOperand(OpNo),
                       MCFixupKind(Alpha::fixup_Alpha_HINT),
                       /*PCRel=*/true, Fixups) &
         0x3fff;
}

/// Make the encoder of Alpha instructions.
MCCodeEmitter *llvm::createAlphaMCCodeEmitter(const MCInstrInfo &MCII,
                                              MCContext &Ctx) {
  return new AlphaMCCodeEmitter(MCII, Ctx);
}

#include "AlphaGenMCCodeEmitter.inc"
