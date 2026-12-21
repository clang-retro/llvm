//===--- AtariTOS.cpp - Atari TOS ToolChain ---------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "AtariTOS.h"

using namespace clang::driver;
using namespace clang::driver::toolchains;
using namespace clang;
using namespace llvm::opt;

/// Uses the sysroot <bin>/../m68k-atari-tos by default.
AtariTOS::AtariTOS(const Driver &D, const llvm::Triple &Triple,
                   const ArgList &Args)
    : M68kSysroot(D, Triple, Args, "m68k-atari-tos") {}

/// Returns the linker. GEMDOS loads the text, data and bss one after another
/// and starts at the first byte of the text, so tos.ld puts the startup code
/// first, then the rest of the code and the read-only data, the data and the
/// bss. llvm-elf2tos turns each 32-bit address into a PRG fixup. The unused
/// functions and data are removed: an ST has 512K to 4M of RAM. libgem (the
/// AES and VDI bindings) comes from atari-sdk.
Tool *AtariTOS::buildLinker() const {
  static const tools::m68ksysroot::LinkerConfig Config = {
      /*Script=*/"tos.ld",           /*SysLib=*/"gem",
      /*Converter=*/"llvm-elf2tos",  /*ConverterSymbols=*/true,
      /*GCSections=*/true,           /*NoROSegment=*/false};
  return new tools::m68ksysroot::Linker(*this, "ataritos::Linker", Config);
}
