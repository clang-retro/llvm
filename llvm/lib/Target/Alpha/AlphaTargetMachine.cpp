//===-- AlphaTargetMachine.cpp - Define TargetMachine for Alpha -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The entry point that InitializeAllTargets() calls for Alpha. There is no
// AlphaTargetMachine yet, so the function registers nothing.
//
//===----------------------------------------------------------------------===//

#include "llvm/Support/Compiler.h"

/// Registers the Alpha target machine. Empty until the code generator exists.
extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void LLVMInitializeAlphaTarget() {}
