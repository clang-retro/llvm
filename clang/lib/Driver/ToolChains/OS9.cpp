//===--- OS9.cpp - OS-9/68K and CD-i ToolChain ------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "OS9.h"

using namespace clang::driver;
using namespace clang::driver::toolchains;
using namespace clang;
using namespace llvm::opt;

/// Uses the sysroot <bin>/../m68k-cdi for the CD-i and <bin>/../m68k-os9
/// for other OS-9 systems by default.
OS9::OS9(const Driver &D, const llvm::Triple &Triple, const ArgList &Args)
    : M68kSysroot(D, Triple, Args,
                  Triple.isOSCDi() ? "m68k-cdi" : "m68k-os9") {}

/// Returns the linker. The module (header, code and constants) and the data
/// area are two address spaces, so os9.ld puts the code after room for the
/// module header, and the data from address 0. llvm-elf2os9 writes the
/// module, whose name is the output file name: OS-9 finds a program on disk
/// by the name of its module. The unused functions and data are removed: a
/// CD-i has 1M of RAM. libcdi comes from cdi-sdk.
Tool *OS9::buildLinker() const {
  static const tools::m68ksysroot::LinkerConfig Config = {
      /*Script=*/"os9.ld",           /*SysLib=*/"cdi",
      /*Converter=*/"llvm-elf2os9",  /*ConverterSymbols=*/false,
      /*GCSections=*/true,           /*NoROSegment=*/false};
  return new tools::m68ksysroot::Linker(*this, "os9::Linker", Config);
}
