//===-- SuperHMCTargetDesc.h - SuperH target descriptions -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SuperH MC factory functions and includes the
// generated enumerations of registers, instructions and subtarget features.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHMCTARGETDESC_H
#define LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHMCTARGETDESC_H

#include "llvm/ADT/StringRef.h"
#include "llvm/MC/MCObjectWriter.h"
#include <cstdint>
#include <memory>

namespace llvm {
class MCAsmBackend;
class MCCodeEmitter;
class MCContext;
class MCInstrInfo;
class MCObjectTargetWriter;
class MCRegisterInfo;
class MCSubtargetInfo;
class MCTargetOptions;
class Target;
class Triple;

namespace SuperH_MC {
/// Returns CPU if it is not empty. Otherwise returns the CPU that the
/// triple names: "sh4" for sh4-*, "sh3" for sh3eb-*. The names "sh",
/// "shel" and "sheb" give "generic" (SH-1).
StringRef selectCPU(const Triple &TT, StringRef CPU);
} // namespace SuperH_MC

/// Make the code emitter, which writes the 16-bit instruction words.
MCCodeEmitter *createSuperHMCCodeEmitter(const MCInstrInfo &MCII,
                                         MCContext &Ctx);

/// Make the assembler backend, which applies the fixups.
MCAsmBackend *createSuperHAsmBackend(const Target &T,
                                     const MCSubtargetInfo &STI,
                                     const MCRegisterInfo &MRI,
                                     const MCTargetOptions &Options);

/// Make the ELF object writer, which selects the relocations.
std::unique_ptr<MCObjectTargetWriter>
createSuperHELFObjectWriter(uint8_t OSABI);

} // namespace llvm

#define GET_REGINFO_ENUM
#include "SuperHGenRegisterInfo.inc"

#define GET_INSTRINFO_ENUM
#define GET_INSTRINFO_MC_HELPER_DECLS
#include "SuperHGenInstrInfo.inc"

#define GET_SUBTARGETINFO_ENUM
#include "SuperHGenSubtargetInfo.inc"

#endif // LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHMCTARGETDESC_H
