//===--- M68kSysroot.h - 68k systems with a clang-retro sysroot -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_M68KSYSROOT_H
#define LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_M68KSYSROOT_H

#include "clang/Driver/Tool.h"
#include "clang/Driver/ToolChain.h"

namespace clang {
namespace driver {
namespace toolchains {

/// The common part of the 68k systems that link with ld.lld against a
/// clang-retro sysroot and then convert the ELF program to the format of the
/// system: AmigaOS, Atari TOS and OS-9 (CD-i). The sysroot is --sysroot, or
/// else <bin>/../<DefaultSysRoot>. It has include/, include/c++/v1 (libc++)
/// and lib/. lib/eh has libc++, libc++abi and libunwind built with C++
/// exceptions; lib has them built without. The driver searches lib/eh first
/// when C++ exceptions are on.
class LLVM_LIBRARY_VISIBILITY M68kSysroot : public ToolChain {
public:
  M68kSysroot(const Driver &D, const llvm::Triple &Triple,
              const llvm::opt::ArgList &Args, llvm::StringRef DefaultSysRoot);

  // No PIC: the code uses absolute addresses, which the loader relocates
  // (AmigaOS, TOS), or PC-relative code and A6-relative data (OS-9).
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

  /// Returns true if C++ exceptions are on. They are on by default, except
  /// on OS-9 (a CD-i has 1M of RAM), the same as in the compiler job.
  bool hasCXXExceptions(const llvm::opt::ArgList &Args) const;

  /// Adds -T and the sysroot's linker script NAME, if the sysroot has it and
  /// the command line has no -T of its own.
  void addLinkerScript(const llvm::opt::ArgList &Args,
                       llvm::opt::ArgStringList &CmdArgs,
                       llvm::StringRef Name) const;

  /// Adds the default libraries, unless -nostdlib or -nodefaultlibs: for
  /// C++, libc++ and libc++abi (and libunwind with exceptions); then, in one
  /// group, libc, the system library SYSLIB (-l<SYSLIB>) if the sysroot has
  /// it, and the compiler-rt builtins.
  void addDefaultLibs(const llvm::opt::ArgList &Args,
                      llvm::opt::ArgStringList &CmdArgs,
                      llvm::StringRef SysLib) const;

protected:
  std::string computeSysRoot() const override;

private:
  std::string DefaultSysRoot;
};

} // end namespace toolchains

namespace tools {
namespace m68ksysroot {

/// What the link of one 68k system needs: the linker script and the system
/// library from the sysroot, the tool that converts the ELF program to the
/// format of the system, and some ld.lld options.
struct LinkerConfig {
  /// The linker script in the sysroot's lib directory.
  const char *Script;
  /// The system library (-l<SysLib>), linked if the sysroot has it.
  const char *SysLib;
  /// The tool that converts the ELF program, such as llvm-elf2hunk.
  const char *Converter;
  /// Pass --symbols to the converter, unless -s.
  bool ConverterSymbols;
  /// Remove the functions and data that nothing uses (--gc-sections).
  bool GCSections;
  /// Put the read-only data in the code segment (--no-rosegment).
  bool NoROSegment;
};

/// Links the program with ld.lld to an m68k ELF file that keeps its
/// relocations (--emit-relocs), then converts that file with the converter
/// of the system. -r stops at the ELF file.
class LLVM_LIBRARY_VISIBILITY Linker final : public Tool {
public:
  Linker(const toolchains::M68kSysroot &TC, const char *Name,
         const LinkerConfig &Config)
      : Tool(Name, "ld.lld", TC), Config(Config) {}
  bool hasIntegratedCPP() const override { return false; }
  bool isLinkJob() const override { return true; }
  void ConstructJob(Compilation &C, const JobAction &JA,
                    const InputInfo &Output, const InputInfoList &Inputs,
                    const llvm::opt::ArgList &TCArgs,
                    const char *LinkingOutput) const override;

private:
  LinkerConfig Config;
};

} // end namespace m68ksysroot
} // end namespace tools
} // end namespace driver
} // end namespace clang

#endif // LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_M68KSYSROOT_H
