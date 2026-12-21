//===--- OS9.h - OS-9/68K and CD-i ToolChain --------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_OS9_H
#define LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_OS9_H

#include "M68kSysroot.h"

namespace clang {
namespace driver {
namespace toolchains {

/// Microware OS-9/68K and CD-RTOS, the OS-9 of the Philips CD-i. Headers and
/// libraries come from a sysroot, by default <bin>/../m68k-cdi for the CD-i
/// ("m68k-cdi", "m68k-cdrtos") and <bin>/../m68k-os9 for other OS-9 systems.
/// Programs are linked as m68k ELF with ld.lld and the sysroot's os9.ld
/// script, keeping relocations, then turned into an OS-9 program module by
/// llvm-elf2os9. C++ exceptions are off by default: a CD-i has 1M of RAM.
class LLVM_LIBRARY_VISIBILITY OS9 : public M68kSysroot {
public:
  OS9(const Driver &D, const llvm::Triple &Triple,
      const llvm::opt::ArgList &Args);

protected:
  Tool *buildLinker() const override;
};

} // end namespace toolchains
} // end namespace driver
} // end namespace clang

#endif // LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_OS9_H
