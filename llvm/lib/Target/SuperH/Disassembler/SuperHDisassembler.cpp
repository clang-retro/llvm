//===-- SuperHDisassembler.cpp - Disassemble SuperH instructions ----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The disassembler reads one 16-bit word and decodes it with the generated
// tables. The FPU instructions decode to their single-precision forms, as
// in GNU objdump, because FPSCR selects the form at run time.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/SuperHFixupKinds.h"
#include "MCTargetDesc/SuperHMCTargetDesc.h"
#include "TargetInfo/SuperHTargetInfo.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCDecoder.h"
#include "llvm/MC/MCDecoderOps.h"
#include "llvm/MC/MCDisassembler/MCDisassembler.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/Endian.h"

using namespace llvm;
using namespace llvm::MCD;

#define DEBUG_TYPE "superh-disassembler"

using DecodeStatus = MCDisassembler::DecodeStatus;

namespace {
class SuperHDisassembler : public MCDisassembler {
  bool IsLittleEndian;

public:
  /// Make the disassembler for the byte order \p IsLittleEndian.
  SuperHDisassembler(const MCSubtargetInfo &STI, MCContext &Ctx,
                     bool IsLittleEndian)
      : MCDisassembler(STI, Ctx), IsLittleEndian(IsLittleEndian) {}

  /// Decode the 16-bit word at the start of \p Bytes.
  DecodeStatus getInstruction(MCInst &Instr, uint64_t &Size,
                              ArrayRef<uint8_t> Bytes, uint64_t Address,
                              raw_ostream &CStream) const override;
};
} // end anonymous namespace

static const MCPhysReg GPRDecoderTable[] = {
    SH::R0, SH::R1, SH::R2,  SH::R3,  SH::R4,  SH::R5,  SH::R6,  SH::R7,
    SH::R8, SH::R9, SH::R10, SH::R11, SH::R12, SH::R13, SH::R14, SH::R15};

static const MCPhysReg BankDecoderTable[] = {
    SH::R0_BANK, SH::R1_BANK, SH::R2_BANK, SH::R3_BANK,
    SH::R4_BANK, SH::R5_BANK, SH::R6_BANK, SH::R7_BANK};

static const MCPhysReg FRDecoderTable[] = {
    SH::FR0, SH::FR1, SH::FR2,  SH::FR3,  SH::FR4,  SH::FR5,  SH::FR6,
    SH::FR7, SH::FR8, SH::FR9,  SH::FR10, SH::FR11, SH::FR12, SH::FR13,
    SH::FR14, SH::FR15};

// Indexed by the 4-bit field of a pair move: drN for even N, xdN-1 for odd.
static const MCPhysReg DRXDDecoderTable[] = {
    SH::DR0,  SH::XD0,  SH::DR2,  SH::XD2,  SH::DR4,  SH::XD4,
    SH::DR6,  SH::XD6,  SH::DR8,  SH::XD8,  SH::DR10, SH::XD10,
    SH::DR12, SH::XD12, SH::DR14, SH::XD14};

static const MCPhysReg FVDecoderTable[] = {SH::FV0, SH::FV4, SH::FV8,
                                           SH::FV12};

/// Add the general register \p RegNo.
static DecodeStatus DecodeGPRRegisterClass(MCInst &MI, unsigned RegNo,
                                           uint64_t Address,
                                           const MCDisassembler *Decoder) {
  if (RegNo > 15)
    return MCDisassembler::Fail;
  MI.addOperand(MCOperand::createReg(GPRDecoderTable[RegNo]));
  return MCDisassembler::Success;
}

/// Add the banked register \p RegNo.
static DecodeStatus DecodeBANKRRegisterClass(MCInst &MI, unsigned RegNo,
                                             uint64_t Address,
                                             const MCDisassembler *Decoder) {
  if (RegNo > 7)
    return MCDisassembler::Fail;
  MI.addOperand(MCOperand::createReg(BankDecoderTable[RegNo]));
  return MCDisassembler::Success;
}

/// Add the single-precision register \p RegNo.
static DecodeStatus DecodeFR32RegisterClass(MCInst &MI, unsigned RegNo,
                                            uint64_t Address,
                                            const MCDisassembler *Decoder) {
  if (RegNo > 15)
    return MCDisassembler::Fail;
  MI.addOperand(MCOperand::createReg(FRDecoderTable[RegNo]));
  return MCDisassembler::Success;
}

/// Add the double register drN, with \p RegNo = N (an even number).
static DecodeStatus DecodeDR64RegisterClass(MCInst &MI, unsigned RegNo,
                                            uint64_t Address,
                                            const MCDisassembler *Decoder) {
  if (RegNo > 15 || (RegNo & 1))
    return MCDisassembler::Fail;
  MI.addOperand(MCOperand::createReg(DRXDDecoderTable[RegNo]));
  return MCDisassembler::Success;
}

/// Add drN or xdN from the 4-bit field \p RegNo of a pair move.
static DecodeStatus DecodeDRXD64RegisterClass(MCInst &MI, unsigned RegNo,
                                              uint64_t Address,
                                              const MCDisassembler *Decoder) {
  if (RegNo > 15)
    return MCDisassembler::Fail;
  MI.addOperand(MCOperand::createReg(DRXDDecoderTable[RegNo]));
  return MCDisassembler::Success;
}

/// Add the vector register fv(4 * RegNo).
static DecodeStatus DecodeFV128RegisterClass(MCInst &MI, unsigned RegNo,
                                             uint64_t Address,
                                             const MCDisassembler *Decoder) {
  if (RegNo > 3)
    return MCDisassembler::Fail;
  MI.addOperand(MCOperand::createReg(FVDecoderTable[RegNo]));
  return MCDisassembler::Success;
}

/// Add r0, an operand without a field.
static DecodeStatus DecodeR0CRegisterClass(MCInst &MI,
                                           const MCDisassembler *Decoder) {
  MI.addOperand(MCOperand::createReg(SH::R0));
  return MCDisassembler::Success;
}

/// Add fr0, an operand without a field.
static DecodeStatus DecodeFR0CRegisterClass(MCInst &MI,
                                            const MCDisassembler *Decoder) {
  MI.addOperand(MCOperand::createReg(SH::FR0));
  return MCDisassembler::Success;
}

/// Add FPUL, an operand without a field.
static DecodeStatus DecodeFPULCRegisterClass(MCInst &MI,
                                             const MCDisassembler *Decoder) {
  MI.addOperand(MCOperand::createReg(SH::FPUL));
  return MCDisassembler::Success;
}

/// Add a signed 8-bit immediate.
static DecodeStatus decodeSImm8(MCInst &MI, unsigned Imm, uint64_t Address,
                                const MCDisassembler *Decoder) {
  MI.addOperand(MCOperand::createImm(int8_t(Imm)));
  return MCDisassembler::Success;
}

/// Add a displacement in bytes: the field times the access size \p Scale.
template <unsigned Scale>
static DecodeStatus decodeDisp(MCInst &MI, unsigned Field, uint64_t Address,
                               const MCDisassembler *Decoder) {
  MI.addOperand(MCOperand::createImm(int64_t(Field) * Scale));
  return MCDisassembler::Success;
}

/// Add a PC-relative operand: the target minus \p Address.
template <unsigned Kind>
static DecodeStatus decodePCRel(MCInst &MI, unsigned Field, uint64_t Address,
                                const MCDisassembler *Decoder) {
  MI.addOperand(
      MCOperand::createImm(SH::decodePCRelOffset(Kind, Field, Address)));
  return MCDisassembler::Success;
}

#include "SuperHGenDisassemblerTables.inc"

DecodeStatus SuperHDisassembler::getInstruction(MCInst &Instr, uint64_t &Size,
                                                ArrayRef<uint8_t> Bytes,
                                                uint64_t Address,
                                                raw_ostream &CStream) const {
  if (Bytes.size() < 2) {
    Size = 0;
    return MCDisassembler::Fail;
  }
  Size = 2;
  uint16_t Insn = support::endian::read<uint16_t>(
      Bytes.data(),
      IsLittleEndian ? llvm::endianness::little : llvm::endianness::big);
  // The double-precision table has the same encodings as the main table.
  // It is for the assembler only.
  (void)DecoderTableSuperHDouble16;
  return decodeInstruction(DecoderTableSuperH16, Instr, Insn, Address, this,
                           STI);
}

/// Make the disassembler of the big-endian target.
static MCDisassembler *createSuperHDisassembler(const Target &T,
                                                const MCSubtargetInfo &STI,
                                                MCContext &Ctx) {
  return new SuperHDisassembler(STI, Ctx, /*IsLittleEndian=*/false);
}

/// Make the disassembler of the little-endian target.
static MCDisassembler *createSuperHLEDisassembler(const Target &T,
                                                  const MCSubtargetInfo &STI,
                                                  MCContext &Ctx) {
  return new SuperHDisassembler(STI, Ctx, /*IsLittleEndian=*/true);
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeSuperHDisassembler() {
  TargetRegistry::RegisterMCDisassembler(getTheSuperHTarget(),
                                         createSuperHDisassembler);
  TargetRegistry::RegisterMCDisassembler(getTheSuperHLETarget(),
                                         createSuperHLEDisassembler);
}
