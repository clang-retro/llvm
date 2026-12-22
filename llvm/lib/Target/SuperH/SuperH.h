//===-- SuperH.h - Top-level interface for SuperH ---------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the entry points of the SuperH code generator: the pass
// constructors and the pass initializers.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_SUPERH_H
#define LLVM_LIB_TARGET_SUPERH_SUPERH_H

#include "MCTargetDesc/SuperHMCTargetDesc.h"
#include "llvm/Support/CodeGen.h"

namespace llvm {
class FunctionPass;
class PassRegistry;
class SuperHTargetMachine;

/// Make the instruction selector.
FunctionPass *createSuperHISelDag(SuperHTargetMachine &TM,
                                  CodeGenOptLevel OptLevel);
/// Make the pass that gives the r0 and fr0 operands physical registers.
FunctionPass *createSuperHFixedRegsPass();
/// Make the pass that sets FPSCR.PR before each floating-point instruction.
FunctionPass *createSuperHFPSCRModePass();
/// Make the pass that puts the constant pools in the code and makes the
/// branches that are out of range longer.
FunctionPass *createSuperHConstantIslandPass();
/// Make the pass that fills the delay slots.
FunctionPass *createSuperHDelaySlotFillerPass();
FunctionPass *createSuperHTargetLoadsPass();

void initializeSuperHDAGToDAGISelLegacyPass(PassRegistry &);
void initializeSuperHAsmPrinterPass(PassRegistry &);
void initializeSuperHFPSCRModePass(PassRegistry &);
void initializeSuperHFixedRegsPass(PassRegistry &);
void initializeSuperHConstantIslandsPass(PassRegistry &);
void initializeSuperHDelaySlotFillerPass(PassRegistry &);
void initializeSuperHTargetLoadsPass(PassRegistry &);
} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_SUPERH_H
