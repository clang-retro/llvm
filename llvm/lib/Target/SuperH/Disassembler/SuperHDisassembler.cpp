//===-- SuperHDisassembler.cpp - Disassemble SuperH instructions ----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The disassembler reads one 16-bit word and decodes it with the generated
// tables. If the word is not a 16-bit instruction, it reads a second word
// and decodes the two words as a 32-bit SH-2A instruction. When the CPU
// has the DSP, the disassembler first reads the DSP tables. The FPU
// instructions decode to their single-precision forms, as in GNU objdump,
// because FPSCR selects the form at run time.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/SuperHDSPCodec.h"
#include "MCTargetDesc/SuperHFixupKinds.h"
#include "MCTargetDesc/SuperHMCTargetDesc.h"
#include "TargetInfo/SuperHTargetInfo.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCDecoder.h"
#include "llvm/MC/MCDecoderOps.h"
#include "llvm/MC/MCDisassembler/MCDisassembler.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCRegisterInfo.h"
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

  /// Decode the instruction at the start of \p Bytes.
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
static DecodeStatus DecodeFPR32RegisterClass(MCInst &MI, unsigned RegNo,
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
/// Add register \p Index of the register class \p RCID. Fail if the class
/// has no register \p Index.
static DecodeStatus decodeRegOfClass(MCInst &MI, unsigned RCID, unsigned Index,
                                     const MCDisassembler *Decoder) {
  const MCRegisterClass &RC =
      Decoder->getContext().getRegisterInfo()->getRegClass(RCID);
  if (Index >= RC.getNumRegs())
    return MCDisassembler::Fail;
  MI.addOperand(MCOperand::createReg(RC.getRegister(Index)));
  return MCDisassembler::Success;
}

// The SHmedia register classes. The classes are in the order of the field
// values. A field that is not a multiple of the register size (dr3, fv5,
// mtrx8) is not valid. GNU objdump prints these names, but GNU as does not
// accept them.
static DecodeStatus DecodeSMGPRRegisterClass(MCInst &MI, unsigned RegNo,
                                             uint64_t Address,
                                             const MCDisassembler *Decoder) {
  return decodeRegOfClass(MI, SH::SMGPRRegClassID, RegNo, Decoder);
}

static DecodeStatus DecodeSMFPRRegisterClass(MCInst &MI, unsigned RegNo,
                                             uint64_t Address,
                                             const MCDisassembler *Decoder) {
  return decodeRegOfClass(MI, SH::SMFPRRegClassID, RegNo, Decoder);
}

static DecodeStatus DecodeSMDPRRegisterClass(MCInst &MI, unsigned RegNo,
                                             uint64_t Address,
                                             const MCDisassembler *Decoder) {
  if (RegNo & 1)
    return MCDisassembler::Fail;
  return decodeRegOfClass(MI, SH::SMDPRRegClassID, RegNo / 2, Decoder);
}

static DecodeStatus decodeSMFV(MCInst &MI, unsigned RegNo, uint64_t Address,
                               const MCDisassembler *Decoder) {
  if (RegNo & 3)
    return MCDisassembler::Fail;
  return decodeRegOfClass(MI, SH::SMFVRRegClassID, RegNo / 4, Decoder);
}

static DecodeStatus DecodeSMMTRXRegisterClass(MCInst &MI, unsigned RegNo,
                                              uint64_t Address,
                                              const MCDisassembler *Decoder) {
  if (RegNo & 15)
    return MCDisassembler::Fail;
  return decodeRegOfClass(MI, SH::SMMTRXRegClassID, RegNo / 16, Decoder);
}

static DecodeStatus DecodeTRCRegisterClass(MCInst &MI, unsigned RegNo,
                                           uint64_t Address,
                                           const MCDisassembler *Decoder) {
  return decodeRegOfClass(MI, SH::TRCRegClassID, RegNo, Decoder);
}

/// Add an SHmedia immediate of \p Bits bits: the field times \p Scale,
/// sign-extended if \p Signed.
template <unsigned Bits, unsigned Scale, bool Signed>
static DecodeStatus decodeSMImm(MCInst &MI, unsigned Field, uint64_t Address,
                                const MCDisassembler *Decoder) {
  int64_t V = Signed ? SignExtend64<Bits>(Field) : int64_t(Field);
  MI.addOperand(MCOperand::createImm(V * Scale));
  return MCDisassembler::Success;
}

/// Add the target of pta, ptb or pt: the offset from the instruction.
static DecodeStatus decodeSMPCRel(MCInst &MI, unsigned Field, uint64_t Address,
                                  const MCDisassembler *Decoder) {
  MI.addOperand(MCOperand::createImm(SignExtend64<16>(Field) * 4));
  return MCDisassembler::Success;
}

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

/// Add the immediate of movi20 (\p Shift = 0) or movi20s (\p Shift = 8):
/// the sign-extended 20-bit field shifted left by \p Shift.
template <unsigned Shift>
static DecodeStatus decodeImm20(MCInst &MI, unsigned Field, uint64_t Address,
                                const MCDisassembler *Decoder) {
  MI.addOperand(MCOperand::createImm(SignExtend64<20>(Field) * (1 << Shift)));
  return MCDisassembler::Success;
}

/// Decode the 32-bit fmov of the SH-2A FPU. The single form and the pair
/// form have the same encoding. As GNU objdump does, select the pair form
/// (fmov.d, displacement times 8) when the register field is even, and the
/// single form (fmov.s, displacement times 4) when it is odd.
static DecodeStatus decodeFMov32(MCInst &MI, uint32_t Insn, uint64_t Address,
                                 const MCDisassembler *Decoder) {
  const unsigned N = (Insn >> 24) & 0xf;
  const unsigned M = (Insn >> 20) & 0xf;
  const unsigned Disp = Insn & 0xfff;
  const bool IsLoad = ((Insn >> 12) & 0xf) == 0x7;
  const unsigned FReg = IsLoad ? N : M;
  const unsigned Base = IsLoad ? M : N;
  const bool IsPair = (FReg & 1) == 0 &&
                      Decoder->getSubtargetInfo().hasFeature(
                          SuperH::FeatureFPUDouble);
  const MCOperand FOp = MCOperand::createReg(
      IsPair ? DRXDDecoderTable[FReg] : FRDecoderTable[FReg]);
  const MCOperand BaseOp = MCOperand::createReg(GPRDecoderTable[Base]);
  const MCOperand DispOp =
      MCOperand::createImm(int64_t(Disp) * (IsPair ? 8 : 4));
  if (IsLoad) {
    MI.setOpcode(IsPair ? SH::FMOVD_LDD12 : SH::FMOVS_LDD12);
    MI.addOperand(FOp);
    MI.addOperand(BaseOp);
  } else {
    MI.setOpcode(IsPair ? SH::FMOVD_STD12 : SH::FMOVS_STD12);
    MI.addOperand(FOp);
    MI.addOperand(BaseOp);
  }
  MI.addOperand(DispOp);
  return MCDisassembler::Success;
}

static const MCPhysReg DSPDecoderTable[] = {
    0,          0,           0,          0,          0,          SH::DSP_A1,
    0,          SH::DSP_A0,  SH::DSP_X0, SH::DSP_X1, SH::DSP_Y0, SH::DSP_Y1,
    SH::DSP_M0, SH::DSP_A1G, SH::DSP_M1, SH::DSP_A0G};

/// Add the DSP register \p RegNo of movs.w and movs.l. The numbers 0 to 4
/// and 6 are not registers.
static DecodeStatus DecodeDSPRRegisterClass(MCInst &MI, unsigned RegNo,
                                            uint64_t Address,
                                            const MCDisassembler *Decoder) {
  if (RegNo > 15 || !DSPDecoderTable[RegNo])
    return MCDisassembler::Fail;
  MI.addOperand(MCOperand::createReg(DSPDecoderTable[RegNo]));
  return MCDisassembler::Success;
}

/// Add the address register of movs.w and movs.l: the field 0 is r4, 1 is
/// r5, 2 is r2 and 3 is r3.
static DecodeStatus decodeMovsAddr(MCInst &MI, unsigned Field, uint64_t Address,
                                   const MCDisassembler *Decoder) {
  Field &= 3;
  MI.addOperand(
      MCOperand::createReg(GPRDecoderTable[Field < 2 ? 4 + Field : Field]));
  return MCDisassembler::Success;
}

/// Returns true if the CPU is the SH4AL-DSP.
static bool isSH4ALDSP(const MCDisassembler *Decoder) {
  return Decoder->getSubtargetInfo().hasFeature(SuperH::FeatureSH4A);
}

/// Decode a double data transfer (1111 00aa aaaa aaaa). The bits must be a
/// valid instruction for the CPU.
static DecodeStatus decodeDSPDDT(MCInst &MI, uint32_t Insn, uint64_t Address,
                                 const MCDisassembler *Decoder) {
  std::string Text;
  if (!SuperHDSP::printDDT(Insn & 0x3ff, isSH4ALDSP(Decoder), Text))
    return MCDisassembler::Fail;
  MI.setOpcode(SH::DSP_DDT);
  MI.addOperand(MCOperand::createImm(Insn & 0x3ff));
  return MCDisassembler::Success;
}

/// Decode a parallel instruction (1111 10aa aaaa aaaa and the DSP
/// operation). The bits must be a valid instruction for the CPU.
static DecodeStatus decodeDSPPPI(MCInst &MI, uint32_t Insn, uint64_t Address,
                                 const MCDisassembler *Decoder) {
  std::string Text;
  if (!SuperHDSP::printPPI(Insn & 0x3ffffff, isSH4ALDSP(Decoder), Text))
    return MCDisassembler::Fail;
  MI.setOpcode(SH::DSP_PPI);
  MI.addOperand(MCOperand::createImm(Insn & 0x3ffffff));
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
  const llvm::endianness E =
      IsLittleEndian ? llvm::endianness::little : llvm::endianness::big;
  // In SHmedia mode each instruction is one 32-bit word in the data byte
  // order.
  if (STI.hasFeature(SuperH::FeatureSHmedia)) {
    if (Bytes.size() < 4) {
      Size = 0;
      return MCDisassembler::Fail;
    }
    Size = 4;
    uint32_t Word = support::endian::read<uint32_t>(Bytes.data(), E);
    return decodeInstruction(DecoderTableSHmedia32, Instr, Word, Address, this,
                             STI);
  }
  Size = 2;
  uint16_t Insn = support::endian::read<uint16_t>(Bytes.data(), E);
  // The double-precision tables have the same encodings as the main tables.
  // They are for the assembler only.
  (void)DecoderTableSuperHDouble16;
  (void)DecoderTableSuperHDouble32;
  DecodeStatus Result;
  if (STI.hasFeature(SuperH::FeatureDSP)) {
    // The DSP instructions use the opcodes of the FPU. A parallel
    // instruction (0xf800-0xfbff) has a second word.
    if ((Insn & 0xfc00) == 0xf800) {
      if (Bytes.size() < 4)
        return MCDisassembler::Fail;
      uint32_t Insn32 = (uint32_t(Insn) << 16) |
                        support::endian::read<uint16_t>(Bytes.data() + 2, E);
      // The first word gives the size, so a word that is not valid also
      // takes 4 bytes, as in GNU objdump.
      Size = 4;
      return decodeInstruction(DecoderTableSuperHDSP32, Instr, Insn32, Address,
                               this, STI);
    }
    Result = decodeInstruction(DecoderTableSuperHDSP16, Instr, Insn, Address,
                               this, STI);
    if (Result != MCDisassembler::Fail)
      return Result;
    Instr.clear();
  }
  Result =
      decodeInstruction(DecoderTableSuperH16, Instr, Insn, Address, this, STI);
  if (Result != MCDisassembler::Fail || Bytes.size() < 4)
    return Result;

  // A 32-bit SH-2A instruction: the first word is the high half.
  uint32_t Insn32 =
      (uint32_t(Insn) << 16) |
      support::endian::read<uint16_t>(Bytes.data() + 2, E);
  Instr.clear();
  Result = decodeInstruction(DecoderTableSuperH32, Instr, Insn32, Address,
                             this, STI);
  if (Result != MCDisassembler::Fail)
    Size = 4;
  return Result;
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
