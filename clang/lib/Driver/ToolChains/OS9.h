//===--- OS9.h - OS-9/68K and CD-i ToolChain --------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_OS9_H
#define LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_OS9_H

#include "clang/Driver/Tool.h"
#include "clang/Driver/ToolChain.h"

namespace clang {
namespace driver {
namespace toolchains {

/// Microware OS-9/68K and CD-RTOS, the OS-9 of the Philips CD-i. Headers and
/// libraries come from a sysroot, by default <bin>/../m68k-cdi for the CD-i
/// ("m68k-cdi", "m68k-cdrtos") and <bin>/../m68k-os9 for other OS-9 systems.
/// Programs are linked as m68k ELF with ld.lld and the sysroot's os9.ld
/// script, keeping relocations, then turned into an OS-9 program module by
/// llvm-elf2os9.
class LLVM_LIBRARY_VISIBILITY OS9 : public ToolChain {
public:
  OS9(const Driver &D, const llvm::Triple &Triple,
      const llvm::opt::ArgList &Args);

  // OS-9 code is position-independent without PIC: the code generator makes
  // PC-relative code and reaches the data through A6. -fpic would ask for a
  // GOT, which OS-9 doesn't have.
  bool isPICDefault() const override { return false; }
  bool isPIEDefault(const llvm::opt::ArgList &Args) const override {
    return false;
  }
  bool isPICDefaultForced() const override { return true; }
  UnwindTableLevel
  getDefaultUnwindTableLevel(const llvm::opt::ArgList &Args) const override {
    return UnwindTableLevel::None;
  }
  RuntimeLibType GetDefaultRuntimeLibType() const override {
    return ToolChain::RLT_CompilerRT;
  }
  CXXStdlibType GetDefaultCXXStdlibType() const override {
    return ToolChain::CST_Libcxx;
  }
  const char *getDefaultLinker() const override { return "ld.lld"; }

  void
  AddClangSystemIncludeArgs(const llvm::opt::ArgList &DriverArgs,
                            llvm::opt::ArgStringList &CC1Args) const override;
  void AddClangCXXStdlibIncludeArgs(
      const llvm::opt::ArgList &DriverArgs,
      llvm::opt::ArgStringList &CC1Args) const override;

protected:
  Tool *buildLinker() const override;
  std::string computeSysRoot() const override;
};

} // end namespace toolchains

namespace tools {
namespace os9 {

class LLVM_LIBRARY_VISIBILITY Linker final : public Tool {
public:
  Linker(const ToolChain &TC) : Tool("os9::Linker", "ld.lld", TC) {}
  bool hasIntegratedCPP() const override { return false; }
  bool isLinkJob() const override { return true; }
  void ConstructJob(Compilation &C, const JobAction &JA,
                    const InputInfo &Output, const InputInfoList &Inputs,
                    const llvm::opt::ArgList &TCArgs,
                    const char *LinkingOutput) const override;
};

} // end namespace os9
} // end namespace tools
} // end namespace driver
} // end namespace clang

#endif // LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_OS9_H
