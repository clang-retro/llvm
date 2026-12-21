//===-- AlphaMCTargetDesc.cpp - Alpha target descriptions -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file registers the Alpha MC layer: register and instruction tables,
// the assembly syntax, the instruction printer, the encoder and the COFF
// object writer.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/AlphaMCTargetDesc.h"
#include "MCTargetDesc/AlphaInstPrinter.h"
#include "MCTargetDesc/AlphaMCAsmInfo.h"
#include "TargetInfo/AlphaTargetInfo.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCCodeEmitter.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstrAnalysis.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/MCWinCOFFStreamer.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/TargetParser/Triple.h"

#define GET_INSTRINFO_MC_DESC
#define ENABLE_INSTR_PREDICATE_VERIFIER
#include "AlphaGenInstrInfo.inc"

#define GET_SUBTARGETINFO_MC_DESC
#include "AlphaGenSubtargetInfo.inc"

#define GET_REGINFO_MC_DESC
#include "AlphaGenRegisterInfo.inc"

using namespace llvm;

/// Return the number (0 to 31) of an integer or a floating-point register.
unsigned Alpha::getRegisterNumber(MCRegister Reg) {
  if (Reg >= Alpha::R0 && Reg <= Alpha::R31)
    return Reg - Alpha::R0;
  assert(Reg >= Alpha::F0 && Reg <= Alpha::F31 && "Not an Alpha register");
  return Reg - Alpha::F0;
}

/// Make the table of Alpha instructions.
static MCInstrInfo *createAlphaMCInstrInfo() {
  auto *X = new MCInstrInfo();
  InitAlphaMCInstrInfo(X);
  return X;
}

/// Make the table of Alpha registers. RA (R26) holds the return address.
static MCRegisterInfo *createAlphaMCRegisterInfo(const Triple &TT) {
  auto *X = new MCRegisterInfo();
  InitAlphaMCRegisterInfo(X, Alpha::R26);
  return X;
}

/// Make the subtarget information. The default CPU is the 21064 (EV4).
static MCSubtargetInfo *
createAlphaMCSubtargetInfo(const Triple &TT, StringRef CPU, StringRef FS) {
  if (CPU.empty())
    CPU = "generic";
  return createAlphaMCSubtargetInfoImpl(TT, CPU, /*TuneCPU=*/CPU, FS);
}

/// Make the assembly syntax: COFF for Windows NT, else ELF. At function
/// entry the CFA is sp.
static MCAsmInfo *createAlphaMCAsmInfo(const MCRegisterInfo &MRI,
                                       const Triple &TT,
                                       const MCTargetOptions &Options) {
  MCAsmInfo *MAI;
  if (TT.isOSBinFormatCOFF())
    MAI = new AlphaCOFFMCAsmInfo(Options);
  else
    MAI = new AlphaELFMCAsmInfo(TT, Options);
  MAI->addInitialFrameState(MCCFIInstruction::cfiDefCfa(
      nullptr, MRI.getDwarfRegNum(Alpha::R30, true), 0));
  return MAI;
}

/// Make the instruction printer.
static MCInstPrinter *createAlphaMCInstPrinter(const Triple &T,
                                               unsigned SyntaxVariant,
                                               const MCAsmInfo &MAI,
                                               const MCInstrInfo &MII,
                                               const MCRegisterInfo &MRI) {
  return new AlphaInstPrinter(MAI, MII, MRI);
}

/// Make the streamer of COFF objects.
static MCStreamer *
createAlphaWinCOFFStreamer(MCContext &Ctx, std::unique_ptr<MCAsmBackend> &&MAB,
                           std::unique_ptr<MCObjectWriter> &&OW,
                           std::unique_ptr<MCCodeEmitter> &&Emitter) {
  return new MCWinCOFFStreamer(Ctx, std::move(MAB), std::move(Emitter),
                               std::move(OW));
}

namespace {

/// Find the targets of Alpha branches for the disassembler.
class AlphaMCInstrAnalysis : public MCInstrAnalysis {
public:
  explicit AlphaMCInstrAnalysis(const MCInstrInfo *Info)
      : MCInstrAnalysis(Info) {}

  /// A branch adds four times its displacement to the address of the next
  /// instruction.
  bool evaluateBranch(const MCInst &Inst, uint64_t Addr, uint64_t Size,
                      uint64_t &Target) const override {
    const MCInstrDesc &Desc = Info->get(Inst.getOpcode());
    for (unsigned I = 0, E = Inst.getNumOperands(); I != E; ++I) {
      if (Desc.operands()[I].OperandType != MCOI::OPERAND_PCREL ||
          !Inst.getOperand(I).isImm())
        continue;
      // The hint of a jump is not a branch target.
      if (Inst.getOpcode() == Alpha::JMP || Inst.getOpcode() == Alpha::JSR ||
          Inst.getOpcode() == Alpha::RET ||
          Inst.getOpcode() == Alpha::JSR_COROUTINE)
        return false;
      Target = Addr + Size + Inst.getOperand(I).getImm() * 4;
      return true;
    }
    return false;
  }
};

} // namespace

/// Make the branch analyzer.
static MCInstrAnalysis *createAlphaInstrAnalysis(const MCInstrInfo *Info) {
  return new AlphaMCInstrAnalysis(Info);
}

/// Register the Alpha MC components.
extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeAlphaTargetMC() {
  Target &T = getTheAlphaTarget();
  TargetRegistry::RegisterMCAsmInfo(T, createAlphaMCAsmInfo);
  TargetRegistry::RegisterMCInstrInfo(T, createAlphaMCInstrInfo);
  TargetRegistry::RegisterMCRegInfo(T, createAlphaMCRegisterInfo);
  TargetRegistry::RegisterMCSubtargetInfo(T, createAlphaMCSubtargetInfo);
  TargetRegistry::RegisterMCInstPrinter(T, createAlphaMCInstPrinter);
  TargetRegistry::RegisterMCCodeEmitter(T, createAlphaMCCodeEmitter);
  TargetRegistry::RegisterMCAsmBackend(T, createAlphaAsmBackend);
  TargetRegistry::RegisterCOFFStreamer(T, createAlphaWinCOFFStreamer);
  TargetRegistry::RegisterMCInstrAnalysis(T, createAlphaInstrAnalysis);
}
