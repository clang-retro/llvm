//===-- SuperHMCTargetDesc.cpp - SuperH target descriptions ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file registers the SuperH MC components for the big-endian (sheb)
// and the little-endian (shel) targets.
//
//===----------------------------------------------------------------------===//

#include "SuperHMCTargetDesc.h"
#include "SuperHELFStreamer.h"
#include "SuperHFixupKinds.h"
#include "SuperHInstPrinter.h"
#include "SuperHMCAsmInfo.h"
#include "TargetInfo/SuperHTargetInfo.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCCodeEmitter.h"
#include "llvm/MC/MCDwarf.h"
#include "llvm/MC/MCELFObjectWriter.h"
#include "llvm/MC/MCELFStreamer.h"
#include "llvm/MC/MCInstrAnalysis.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include "llvm/TargetParser/Triple.h"

using namespace llvm;

#define GET_INSTRINFO_MC_DESC
#define ENABLE_INSTR_PREDICATE_VERIFIER
#include "SuperHGenInstrInfo.inc"

#define GET_SUBTARGETINFO_MC_DESC
#include "SuperHGenSubtargetInfo.inc"

#define GET_REGINFO_MC_DESC
#include "SuperHGenRegisterInfo.inc"

/// Make the instruction table.
static MCInstrInfo *createSuperHMCInstrInfo() {
  MCInstrInfo *X = new MCInstrInfo();
  InitSuperHMCInstrInfo(X);
  return X;
}

/// Make the register table. PR holds the return address.
static MCRegisterInfo *createSuperHMCRegisterInfo(const Triple &TT) {
  MCRegisterInfo *X = new MCRegisterInfo();
  InitSuperHMCRegisterInfo(X, SH::PR);
  return X;
}

/// Returns CPU if it is not empty. Otherwise returns the CPU of the
/// sub-architecture in the triple. An architecture name without an ISA
/// number ("sh", "shel", "sheb") gives "generic".
StringRef SuperH_MC::selectCPU(const Triple &TT, StringRef CPU) {
  if (!CPU.empty())
    return CPU;
  StringRef Arch = TT.getArchName();
  if (!Arch.starts_with("sh") || Arch.size() < 3 || !isDigit(Arch[2]))
    return "generic";
  switch (TT.getSubArch()) {
  case Triple::SuperHSubArch_1:
    return "sh1";
  case Triple::SuperHSubArch_2:
  case Triple::SuperHSubArch_2a:
    return "sh2";
  case Triple::SuperHSubArch_2e:
    return "sh2e";
  case Triple::SuperHSubArch_3:
    return "sh3";
  case Triple::SuperHSubArch_3e:
    return "sh3e";
  case Triple::SuperHSubArch_4:
    return "sh4";
  case Triple::SuperHSubArch_4a:
    return "sh4a";
  case Triple::SuperHSubArch_5:
    return "sh5";
  default:
    return "generic";
  }
}

uint16_t SuperH_MC::getCOFFMachine(const MCSubtargetInfo &STI) {
  return STI.hasFeature(SuperH::FeatureSH4) ? COFF::IMAGE_FILE_MACHINE_SH4
                                            : COFF::IMAGE_FILE_MACHINE_SH3;
}

/// Make the subtarget information. An empty CPU name selects the CPU of
/// the triple.
static MCSubtargetInfo *
createSuperHMCSubtargetInfo(const Triple &TT, StringRef CPU, StringRef FS) {
  CPU = SuperH_MC::selectCPU(TT, CPU);
  return createSuperHMCSubtargetInfoImpl(TT, CPU, /*TuneCPU=*/CPU, FS);
}

/// Make the instruction printer of the GNU syntax.
static MCInstPrinter *createSuperHMCInstPrinter(const Triple &T,
                                                unsigned SyntaxVariant,
                                                const MCAsmInfo &MAI,
                                                const MCInstrInfo &MII,
                                                const MCRegisterInfo &MRI) {
  return new SuperHInstPrinter(MAI, MII, MRI);
}

/// Make the assembly properties.
static MCAsmInfo *createSuperHMCAsmInfo(const MCRegisterInfo &MRI,
                                        const Triple &TT,
                                        const MCTargetOptions &Options) {
  MCAsmInfo *MAI;
  if (TT.isOSBinFormatCOFF())
    MAI = new SuperHCOFFMCAsmInfo(TT, Options);
  else
    MAI = new SuperHMCAsmInfo(TT, Options);
  // At function entry the CFA is the stack pointer.
  MAI->addInitialFrameState(MCCFIInstruction::cfiDefCfa(
      nullptr, MRI.getDwarfRegNum(SH::R15, true), 0));
  return MAI;
}

namespace {
/// The instruction analysis. It finds the targets of the PC-relative
/// branches for the disassembler.
class SuperHMCInstrAnalysis : public MCInstrAnalysis {
public:
  /// Make the analysis for the instruction table \p Info.
  explicit SuperHMCInstrAnalysis(const MCInstrInfo *Info)
      : MCInstrAnalysis(Info) {}

  /// Set \p Target to the target of a bt, bf, bra or bsr at \p Addr.
  bool evaluateBranch(const MCInst &Inst, uint64_t Addr, uint64_t Size,
                      uint64_t &Target) const override {
    switch (Inst.getOpcode()) {
    case SH::BT:
    case SH::BF:
    case SH::BTS:
    case SH::BFS:
    case SH::BRA:
    case SH::BSR:
      if (!Inst.getOperand(0).isImm())
        return false;
      Target = Addr + Inst.getOperand(0).getImm();
      return true;
    default:
      return false;
    }
  }
};
} // end anonymous namespace

/// Return the e_flags machine value of GNU as for the subtarget \p STI.
static unsigned getEFlags(const MCSubtargetInfo &STI) {
  bool FPU = STI.hasFeature(SuperH::FeatureFPU);
  if (STI.hasFeature(SuperH::FeatureDSP)) {
    if (STI.hasFeature(SuperH::FeatureSH4A))
      return ELF::EF_SH4AL_DSP;
    return STI.hasFeature(SuperH::FeatureSH3) ? ELF::EF_SH3_DSP
                                              : ELF::EF_SH_DSP;
  }
  if (STI.hasFeature(SuperH::FeatureSH5))
    return ELF::EF_SH5;
  if (STI.hasFeature(SuperH::FeatureSH4A))
    return FPU ? ELF::EF_SH4A : ELF::EF_SH4A_NOFPU;
  if (STI.hasFeature(SuperH::FeatureSH4))
    return FPU ? ELF::EF_SH4 : ELF::EF_SH4_NOFPU;
  if (STI.hasFeature(SuperH::FeatureSH3))
    return FPU ? ELF::EF_SH3E : ELF::EF_SH3;
  if (STI.hasFeature(SuperH::FeatureSH2A))
    return FPU ? ELF::EF_SH2A : ELF::EF_SH2A_NOFPU;
  if (STI.hasFeature(SuperH::FeatureJ2))
    return ELF::EF_SHJ2;
  if (STI.hasFeature(SuperH::FeatureSH2))
    return FPU ? ELF::EF_SH2E : ELF::EF_SH2;
  return ELF::EF_SH1;
}

namespace {
/// The target streamer of the ELF object path. It sets e_flags to the CPU,
/// as GNU as does with --isa, and gives the SH-5 mode to the streamer.
class SuperHTargetELFStreamer : public SuperHTargetStreamer {
public:
  /// Make the streamer and set e_flags.
  SuperHTargetELFStreamer(MCStreamer &S, const MCSubtargetInfo &STI)
      : SuperHTargetStreamer(S) {
    ELFObjectWriter &W = getELFStreamer().getWriter();
    W.setELFHeaderEFlags(getEFlags(STI));
    if (STI.hasFeature(SuperH::FeatureSH5))
      getELFStreamer().setSH5Mode(STI.hasFeature(SuperH::FeatureSHmedia));
  }

  void setSH5Mode(bool SHmedia) override {
    getELFStreamer().setSH5Mode(SHmedia);
  }

  /// Write the SH-5 code ranges before the object file.
  void finish() override { getELFStreamer().finishCodeRanges(); }

private:
  SuperHELFStreamer &getELFStreamer() {
    return static_cast<SuperHELFStreamer &>(getStreamer());
  }
};
} // end anonymous namespace

/// Make the target streamer of the object path. COFF objects need no
/// target streamer: the object writer gets the machine type.
static MCTargetStreamer *
createSuperHObjectTargetStreamer(MCStreamer &S, const MCSubtargetInfo &STI) {
  if (STI.getTargetTriple().isOSBinFormatCOFF())
    return new SuperHTargetStreamer(S);
  return new SuperHTargetELFStreamer(S, STI);
}

/// Make the ELF object streamer.
static MCStreamer *
createSuperHELFStreamer(const Triple &T, MCContext &Ctx,
                        std::unique_ptr<MCAsmBackend> &&TAB,
                        std::unique_ptr<MCObjectWriter> &&OW,
                        std::unique_ptr<MCCodeEmitter> &&Emitter) {
  return new SuperHELFStreamer(
      Ctx, std::move(TAB), std::move(OW), std::move(Emitter),
      std::unique_ptr<const MCInstrInfo>(createSuperHMCInstrInfo()));
}

/// Make the instruction analysis.
static MCInstrAnalysis *createSuperHMCInstrAnalysis(const MCInstrInfo *Info) {
  return new SuperHMCInstrAnalysis(Info);
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeSuperHTargetMC() {
  for (Target *T : {&getTheSuperHTarget(), &getTheSuperHLETarget()}) {
    TargetRegistry::RegisterMCAsmInfo(*T, createSuperHMCAsmInfo);
    TargetRegistry::RegisterMCInstrInfo(*T, createSuperHMCInstrInfo);
    TargetRegistry::RegisterMCRegInfo(*T, createSuperHMCRegisterInfo);
    TargetRegistry::RegisterMCSubtargetInfo(*T, createSuperHMCSubtargetInfo);
    TargetRegistry::RegisterMCInstPrinter(*T, createSuperHMCInstPrinter);
    TargetRegistry::RegisterMCInstrAnalysis(*T, createSuperHMCInstrAnalysis);
    TargetRegistry::RegisterMCCodeEmitter(*T, createSuperHMCCodeEmitter);
    TargetRegistry::RegisterMCAsmBackend(*T, createSuperHAsmBackend);
    TargetRegistry::RegisterObjectTargetStreamer(
        *T, createSuperHObjectTargetStreamer);
    TargetRegistry::RegisterCOFFStreamer(*T, createSuperHWinCOFFStreamer);
    TargetRegistry::RegisterELFStreamer(*T, createSuperHELFStreamer);
  }
}
