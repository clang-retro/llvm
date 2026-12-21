//===--- AtariTOS.h - Atari TOS ToolChain -----------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_ATARITOS_H
#define LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_ATARITOS_H

#include "M68kSysroot.h"

namespace clang {
namespace driver {
namespace toolchains {

/// Atari TOS (TOS 1.x to 4.x and EmuTOS) on 68k. Headers and libraries come
/// from a sysroot, by default <bin>/../m68k-atari-tos. Programs are linked as
/// m68k ELF with ld.lld and the sysroot's tos.ld script, keeping relocations,
/// then turned into a PRG executable by llvm-elf2tos.
class LLVM_LIBRARY_VISIBILITY AtariTOS : public M68kSysroot {
public:
  AtariTOS(const Driver &D, const llvm::Triple &Triple,
           const llvm::opt::ArgList &Args);

protected:
  Tool *buildLinker() const override;
};

} // end namespace toolchains
} // end namespace driver
} // end namespace clang

#endif // LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_ATARITOS_H
