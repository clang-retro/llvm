//===--- SuperH.h - SuperH-specific Tool Helpers ----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_ARCH_SUPERH_H
#define LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_ARCH_SUPERH_H

#include "clang/Driver/Driver.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Option/Option.h"
#include "llvm/TargetParser/Triple.h"
#include <string>
#include <vector>

namespace clang {
namespace driver {
namespace tools {
namespace superh {

/// Changes the triple for the SH-5 options. The SH-5 ABI has its own data
/// layout, so -m5-compact and -m5-compact-nofpu select the "sh5" triple,
/// and an option for an older CPU (-m1 to -m4al) on an "sh5" triple
/// removes the SH-5 part.
void adjustSuperHTriple(const llvm::opt::ArgList &Args, llvm::Triple &Triple);

/// Returns the CPU: the last GCC CPU option (-m1 to -m5-compact-nofpu), or
/// -mcpu=, or the CPU that the triple names ("sh4" for sh4-*).
std::string getSuperHTargetCPU(const llvm::opt::ArgList &Args,
                               const llvm::Triple &Triple);

/// Adds the FPU mode features of -m4-single and -m4-single-only, and the
/// fsca and fsrra features.
void getSuperHTargetFeatures(const Driver &D, const llvm::Triple &Triple,
                             const llvm::opt::ArgList &Args,
                             std::vector<llvm::StringRef> &Features);

} // end namespace superh
} // end namespace tools
} // end namespace driver
} // end namespace clang

#endif // LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_ARCH_SUPERH_H
