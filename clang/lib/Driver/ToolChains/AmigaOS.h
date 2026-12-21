//===--- AmigaOS.h - AmigaOS ToolChain --------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_AMIGAOS_H
#define LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_AMIGAOS_H

#include "M68kSysroot.h"

namespace clang {
namespace driver {
namespace toolchains {

/// Classic AmigaOS (Kickstart 1.x to 3.x) on 68k. Headers and libraries come
/// from a sysroot, by default <bin>/../m68k-amigaos. Programs are linked as
/// m68k ELF with ld.lld and the sysroot's amiga.ld script, keeping
/// relocations, then turned into a Hunk executable by llvm-elf2hunk.
class LLVM_LIBRARY_VISIBILITY AmigaOS : public M68kSysroot {
public:
  AmigaOS(const Driver &D, const llvm::Triple &Triple,
          const llvm::opt::ArgList &Args);

protected:
  Tool *buildLinker() const override;
};

} // end namespace toolchains
} // end namespace driver
} // end namespace clang

#endif // LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_AMIGAOS_H
