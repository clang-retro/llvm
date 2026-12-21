//===--- NeXTSTEP.h - NeXTSTEP ToolChain ------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_NEXTSTEP_H
#define LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_NEXTSTEP_H

#include "clang/Driver/Tool.h"
#include "clang/Driver/ToolChain.h"

namespace clang {
namespace driver {
namespace toolchains {

/// NeXTSTEP 3.x and OPENSTEP 4.x on 68k and i386 (m68k-next-nextstep3,
/// i386-next-nextstep3, i386-next-openstep4). Headers and libraries come
/// from a sysroot, by default <bin>/../<triple>, with usr/include and
/// usr/lib. Programs are Mach-O executables, linked by Apple's classic
/// linker (ld_classic from cctools), which still writes 68k and i386 files
/// for NeXT and links against NeXTSTEP's fixed-address shared libraries.
class LLVM_LIBRARY_VISIBILITY NeXTSTEP : public ToolChain {
public:
  NeXTSTEP(const Driver &D, const llvm::Triple &Triple,
           const llvm::opt::ArgList &Args);

  bool isPICDefault() const override { return false; }
  bool isPIEDefault(const llvm::opt::ArgList &Args) const override {
    return false;
  }
  /// Programs are static, and the 68k back end has no Mach-O relocations
  /// for position-independent code, so -fPIC and -fPIE are ignored.
  bool isPICDefaultForced() const override { return true; }
  /// ld_classic cannot place the compact unwind section, and C programs need
  /// no unwind tables. C++ functions that can throw still get their FDEs in
  /// __TEXT,__eh_frame, which is a regular section on NeXTSTEP.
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
  const char *getDefaultLinker() const override { return "ld_classic"; }
  /// The objects are assembled by clang itself: NeXT's assembler syntax is
  /// not the one clang prints.
  bool IsIntegratedAssemblerDefault() const override { return true; }
  /// NeXT's linker has no use for the DWARF unwind or debug sections of
  /// newer Mach-O files, so -g uses the old DWARF 2.
  unsigned GetDefaultDwarfVersion() const override { return 2; }
  /// Objective-C uses NeXT's run time: the fragile ABI with the __OBJC
  /// segment, which the C library of the sysroot supplies.
  ObjCRuntime getDefaultObjCRuntime(bool isNonFragile) const override;

  void
  AddClangSystemIncludeArgs(const llvm::opt::ArgList &DriverArgs,
                            llvm::opt::ArgStringList &CC1Args) const override;
  void AddClangCXXStdlibIncludeArgs(
      const llvm::opt::ArgList &DriverArgs,
      llvm::opt::ArgStringList &CC1Args) const override;
  void AddCXXStdlibLibArgs(const llvm::opt::ArgList &Args,
                           llvm::opt::ArgStringList &CmdArgs) const override;

  /// The name of the architecture for ld_classic's -arch option.
  const char *getLinkerArchName() const;

protected:
  Tool *buildLinker() const override;
  std::string computeSysRoot() const override;
};

} // end namespace toolchains

namespace tools {
namespace nextstep {

/// Links a NeXTSTEP program with ld_classic.
class LLVM_LIBRARY_VISIBILITY Linker final : public Tool {
public:
  Linker(const ToolChain &TC) : Tool("nextstep::Linker", "ld_classic", TC) {}
  bool hasIntegratedCPP() const override { return false; }
  bool isLinkJob() const override { return true; }
  void ConstructJob(Compilation &C, const JobAction &JA,
                    const InputInfo &Output, const InputInfoList &Inputs,
                    const llvm::opt::ArgList &TCArgs,
                    const char *LinkingOutput) const override;
};

} // end namespace nextstep
} // end namespace tools
} // end namespace driver
} // end namespace clang

#endif // LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_NEXTSTEP_H
