//===-- AlphaMCTargetDesc.cpp - Alpha Target Descriptions -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The entry point that InitializeAllTargetMCs() calls for Alpha. The object
// file tools (llvm-ar, llvm-readobj) link it. There is no MC layer yet, so
// the function registers nothing.
//
//===----------------------------------------------------------------------===//

#include "llvm/Support/Compiler.h"

/// Registers the Alpha MC components. Empty until the MC layer exists.
extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeAlphaTargetMC() {}
