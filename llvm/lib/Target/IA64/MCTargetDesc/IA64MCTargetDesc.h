//===-- IA64MCTargetDesc.h - IA64 Target Descriptions -----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file provides IA64 specific target descriptions.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64MCTARGETDESC_H
#define LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64MCTARGETDESC_H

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

/// Make the IA-64 code emitter (object output).
MCCodeEmitter *createIA64MCCodeEmitter(const MCInstrInfo &MCII, MCContext &Ctx);

/// Make the IA-64 assembler backend (fixups and no-op fill).
MCAsmBackend *createIA64AsmBackend(const Target &T, const MCSubtargetInfo &STI,
                                   const MCRegisterInfo &MRI,
                                   const MCTargetOptions &Options);

/// Make the IA-64 ELF object writer.
std::unique_ptr<MCObjectTargetWriter> createIA64ELFObjectWriter(uint8_t OSABI);
} // namespace llvm

// Defines symbolic names for IA64 registers. This defines a mapping from
// register name to register number.
#define GET_REGINFO_ENUM
#include "IA64GenRegisterInfo.inc"

// Defines symbolic names for the IA64 instructions.
#define GET_INSTRINFO_ENUM
#define GET_INSTRINFO_MC_HELPER_DECLS
#include "IA64GenInstrInfo.inc"

namespace llvm {
namespace IA64 {
/// One predicated form (NAME_P) and its base instruction. OldIdx is the
/// index of the operand that holds the old value of the first result, or 0
/// if the form has none.
struct IA64PredForm {
  unsigned Base;
  unsigned Pred;
  uint8_t OldIdx;
};

/// One compare with two targets (NAME_PAIR) and its one-target compare.
struct IA64PairForm {
  unsigned Base;
  unsigned Pair;
};

#define GET_IA64PredForms_DECL
#define GET_IA64PairForms_DECL
#include "IA64GenSearchableTables.inc"
} // namespace IA64
} // namespace llvm

#endif // LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64MCTARGETDESC_H
