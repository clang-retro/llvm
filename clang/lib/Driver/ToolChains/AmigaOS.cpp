//===--- AmigaOS.cpp - AmigaOS ToolChain ------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "AmigaOS.h"

using namespace clang::driver;
using namespace clang::driver::toolchains;
using namespace clang;
using namespace llvm::opt;

/// Uses the sysroot <bin>/../m68k-amigaos by default.
AmigaOS::AmigaOS(const Driver &D, const llvm::Triple &Triple,
                 const ArgList &Args)
    : M68kSysroot(D, Triple, Args, "m68k-amigaos") {}

/// Returns the linker. LoadSeg() puts each hunk (code, data, bss) at its own
/// address and starts the program at the first byte of the first hunk.
/// amiga.ld puts the startup code first, and the read-only data and the C++
/// exception tables in the code hunk: the exception tables point to the code
/// PC-relative. llvm-elf2hunk turns each 32-bit address into a HUNK_RELOC32
/// entry. The unused functions and data are removed: an Amiga 500 has 512K
/// of chip memory. libamiga (the OS call stubs) comes from the NDK headers
/// in the sysroot.
Tool *AmigaOS::buildLinker() const {
  static const tools::m68ksysroot::LinkerConfig Config = {
      /*Script=*/"amiga.ld",          /*SysLib=*/"amiga",
      /*Converter=*/"llvm-elf2hunk",  /*ConverterSymbols=*/true,
      /*GCSections=*/true,            /*NoROSegment=*/true};
  return new tools::m68ksysroot::Linker(*this, "amigaos::Linker", Config);
}
