//===-- Alpha.h - Top-level interface for Alpha -----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the entry points of the Alpha code generator: the pass
// constructors, the pass initializers and the operand flags.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_ALPHA_ALPHA_H
#define LLVM_LIB_TARGET_ALPHA_ALPHA_H

#include "MCTargetDesc/AlphaMCTargetDesc.h"
#include "llvm/Support/CodeGen.h"

namespace llvm {
class FunctionPass;
class PassRegistry;
class AlphaTargetMachine;

namespace AlphaII {
/// The target flags of a symbol operand. They select the part of the
/// address that the instruction uses.
enum TOF : unsigned {
  MO_None,
  /// %hi(sym), for LDAH.
  MO_HI,
  /// %lo(sym), for LDA and the memory instructions.
  MO_LO,
};
} // namespace AlphaII

/// Make the instruction selector.
FunctionPass *createAlphaISelDag(AlphaTargetMachine &TM,
                                 CodeGenOptLevel OptLevel);

/// Make the pass that expands the compare-and-swap pseudos into LDx_L and
/// STx_C loops after register allocation.
FunctionPass *createAlphaExpandAtomicPseudoPass();

void initializeAlphaDAGToDAGISelLegacyPass(PassRegistry &);
void initializeAlphaExpandAtomicPseudoPass(PassRegistry &);
void initializeAlphaAsmPrinterPass(PassRegistry &);
} // namespace llvm

#endif // LLVM_LIB_TARGET_ALPHA_ALPHA_H
