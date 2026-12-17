//===-- AlphaDisassembler.cpp - Disassemble Alpha code ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file decodes Alpha instructions. Each instruction is one little-endian
// 32-bit word.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/AlphaMCTargetDesc.h"
#include "TargetInfo/AlphaTargetInfo.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCDecoder.h"
#include "llvm/MC/MCDecoderOps.h"
#include "llvm/MC/MCDisassembler/MCDisassembler.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;
using namespace llvm::MCD;

#define DEBUG_TYPE "alpha-disassembler"

using DecodeStatus = MCDisassembler::DecodeStatus;

namespace {

/// Decode Alpha instructions.
class AlphaDisassembler : public MCDisassembler {
public:
  AlphaDisassembler(const MCSubtargetInfo &STI, MCContext &Ctx)
      : MCDisassembler(STI, Ctx) {}

  /// Decode the instruction at the start of \p Bytes.
  DecodeStatus getInstruction(MCInst &MI, uint64_t &Size,
                              ArrayRef<uint8_t> Bytes, uint64_t Address,
                              raw_ostream &CStream) const override;
};

} // namespace

/// Add the integer register \p RegNo to \p Inst.
static DecodeStatus DecodeGPRCRegisterClass(MCInst &Inst, uint64_t RegNo,
                                            uint64_t Address,
                                            const MCDisassembler *Decoder) {
  if (RegNo > 31)
    return MCDisassembler::Fail;
  Inst.addOperand(MCOperand::createReg(Alpha::R0 + RegNo));
  return MCDisassembler::Success;
}

/// Add the floating-point register \p RegNo to \p Inst.
static DecodeStatus DecodeF8RCRegisterClass(MCInst &Inst, uint64_t RegNo,
                                            uint64_t Address,
                                            const MCDisassembler *Decoder) {
  if (RegNo > 31)
    return MCDisassembler::Fail;
  Inst.addOperand(MCOperand::createReg(Alpha::F0 + RegNo));
  return MCDisassembler::Success;
}

/// Add a sign-extended \p N-bit immediate to \p Inst.
template <unsigned N>
static DecodeStatus decodeSImmOperand(MCInst &Inst, uint64_t Imm,
                                      uint64_t Address,
                                      const MCDisassembler *Decoder) {
  Inst.addOperand(MCOperand::createImm(SignExtend64<N>(Imm)));
  return MCDisassembler::Success;
}

/// Add an unsigned \p N-bit immediate to \p Inst.
template <unsigned N>
static DecodeStatus decodeUImmOperand(MCInst &Inst, uint64_t Imm,
                                      uint64_t Address,
                                      const MCDisassembler *Decoder) {
  assert(isUInt<N>(Imm) && "Immediate is too wide");
  Inst.addOperand(MCOperand::createImm(Imm));
  return MCDisassembler::Success;
}

#include "AlphaGenDisassemblerTables.inc"

DecodeStatus AlphaDisassembler::getInstruction(MCInst &MI, uint64_t &Size,
                                               ArrayRef<uint8_t> Bytes,
                                               uint64_t Address,
                                               raw_ostream &CStream) const {
  if (Bytes.size() < 4) {
    Size = 0;
    return MCDisassembler::Fail;
  }
  Size = 4;
  uint32_t Insn = support::endian::read32le(Bytes.data());

  // The named PALcode calls (bpt, imb) come before the generic CALL_PAL.
  DecodeStatus Result = decodeInstruction(DecoderTableAlphaNamedPAL32, MI, Insn,
                                          Address, this, STI);
  if (Result != MCDisassembler::Fail)
    return Result;
  return decodeInstruction(DecoderTableAlpha32, MI, Insn, Address, this, STI);
}

/// Make the Alpha disassembler.
static MCDisassembler *createAlphaDisassembler(const Target &T,
                                               const MCSubtargetInfo &STI,
                                               MCContext &Ctx) {
  return new AlphaDisassembler(STI, Ctx);
}

/// Register the Alpha disassembler.
extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeAlphaDisassembler() {
  TargetRegistry::RegisterMCDisassembler(getTheAlphaTarget(),
                                         createAlphaDisassembler);
}
