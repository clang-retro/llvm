//===--- MacOSClassic.cpp - Classic Mac OS ToolChain ------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MacOSClassic.h"
#include "Gnu.h"
#include "clang/Driver/CommonArgs.h"
#include "clang/Driver/Compilation.h"
#include "clang/Driver/Driver.h"
#include "clang/Driver/InputInfo.h"
#include "clang/Options/Options.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/VirtualFileSystem.h"

using namespace clang::driver;
using namespace clang::driver::toolchains;
using namespace clang::driver::tools;
using namespace clang;
using namespace llvm::opt;

MacOSClassic::MacOSClassic(const Driver &D, const llvm::Triple &Triple,
                           const ArgList &Args)
    : ToolChain(D, Triple, Args) {
  getProgramPaths().push_back(getDriver().Dir);
  SmallString<128> LibDir(computeSysRoot());
  llvm::sys::path::append(LibDir, "lib");
  // The clang-retro sysroot has one library directory for each CPU.
  SmallString<128> CPULibDir(LibDir);
  llvm::sys::path::append(
      CPULibDir, getTriple().getArch() == llvm::Triple::m68k ? "m68k" : "ppc");
  if (getVFS().exists(CPULibDir))
    getFilePaths().push_back(std::string(CPULibDir));
  getFilePaths().push_back(std::string(LibDir));
}

/// Returns the sysroot: --sysroot, else <bin>/../sysroots/macos-classic (the
/// clang-retro install), else <bin>/../<arch>-apple-macos (the Retro68 layout).
std::string MacOSClassic::computeSysRoot() const {
  if (!getDriver().SysRoot.empty())
    return getDriver().SysRoot;
  SmallString<128> Dir(getDriver().Dir);
  llvm::sys::path::append(Dir, "..", "sysroots", "macos-classic");
  if (getVFS().exists(Dir))
    return std::string(Dir);
  Dir = getDriver().Dir;
  llvm::sys::path::append(Dir, "..",
                          getTriple().getArchName() + "-apple-macos");
  return std::string(Dir);
}

/// Returns the name of the directory that has the target's own C++ library
/// headers in the clang-retro sysroot (for example, __config_site).
StringRef MacOSClassic::getSysRootTargetName() const {
  return getTriple().getArch() == llvm::Triple::m68k ? "m68k-apple-macos"
                                                     : "powerpc-apple-macos9";
}

/// Returns <sysroot>/lib/include, where the clang-retro sysroot keeps the C
/// and C++ library headers, or an empty string if the sysroot has no such
/// directory (the Retro68 layout).
std::string MacOSClassic::getLibIncludeDir() const {
  SmallString<128> Dir(computeSysRoot());
  llvm::sys::path::append(Dir, "lib", "include");
  return getVFS().exists(Dir) ? std::string(Dir) : std::string();
}

/// Adds clang's own headers, then the Toolbox headers (<sysroot>/include),
/// then the C library headers (<sysroot>/lib/include), in the order that the
/// sysroot's macapp.py uses.
void MacOSClassic::AddClangSystemIncludeArgs(const ArgList &DriverArgs,
                                             ArgStringList &CC1Args) const {
  if (DriverArgs.hasArg(options::OPT_nostdinc))
    return;
  if (!DriverArgs.hasArg(options::OPT_nobuiltininc)) {
    SmallString<128> Dir(getDriver().ResourceDir);
    llvm::sys::path::append(Dir, "include");
    addSystemInclude(DriverArgs, CC1Args, Dir);
  }
  if (DriverArgs.hasArg(options::OPT_nostdlibinc))
    return;
  SmallString<128> Dir(computeSysRoot());
  llvm::sys::path::append(Dir, "include");
  addSystemInclude(DriverArgs, CC1Args, Dir);
  std::string LibInclude = getLibIncludeDir();
  if (!LibInclude.empty())
    addSystemInclude(DriverArgs, CC1Args, LibInclude);
}

/// Adds the C++ library headers. In the clang-retro sysroot they are in
/// lib/include/c++/v1 (libc++) or lib/include/c++/VERSION (libstdc++, the
/// newest version), each with a directory for the target's own headers. In
/// the Retro68 layout, libc++ is in include/c++/v1.
void MacOSClassic::AddClangCXXStdlibIncludeArgs(const ArgList &DriverArgs,
                                                ArgStringList &CC1Args) const {
  if (DriverArgs.hasArg(options::OPT_nostdinc, options::OPT_nostdlibinc,
                        options::OPT_nostdincxx))
    return;
  std::string LibInclude = getLibIncludeDir();
  if (LibInclude.empty()) {
    SmallString<128> Dir(computeSysRoot());
    llvm::sys::path::append(Dir, "include", "c++", "v1");
    addSystemInclude(DriverArgs, CC1Args, Dir);
    return;
  }

  SmallString<128> Base(LibInclude);
  llvm::sys::path::append(Base, "c++");
  std::string Version = "v1";
  if (GetCXXStdlibType(DriverArgs) == ToolChain::CST_Libstdcxx) {
    // Find the newest version that has the target's headers.
    Version.clear();
    Generic_GCC::GCCVersion Newest = Generic_GCC::GCCVersion::Parse("0.0.0");
    std::error_code EC;
    for (llvm::vfs::directory_iterator I = getVFS().dir_begin(Base, EC), E;
         !EC && I != E; I.increment(EC)) {
      StringRef Name = llvm::sys::path::filename(I->path());
      auto V = Generic_GCC::GCCVersion::Parse(Name);
      SmallString<128> TargetDir(I->path());
      llvm::sys::path::append(TargetDir, getSysRootTargetName());
      if (V.Major > 0 && Newest < V && getVFS().exists(TargetDir)) {
        Newest = V;
        Version = Name.str();
      }
    }
    if (Version.empty())
      return;
  }

  SmallString<128> Top(Base);
  llvm::sys::path::append(Top, Version);
  SmallString<128> TargetDir(Top);
  llvm::sys::path::append(TargetDir, getSysRootTargetName());
  addSystemInclude(DriverArgs, CC1Args, TargetDir);
  addSystemInclude(DriverArgs, CC1Args, Top);
}

Tool *MacOSClassic::buildLinker() const {
  return new tools::macosclassic::Linker(*this);
}

void macosclassic::Linker::ConstructJob(Compilation &C, const JobAction &JA,
                                        const InputInfo &Output,
                                        const InputInfoList &Inputs,
                                        const ArgList &Args,
                                        const char *LinkingOutput) const {
  const ToolChain &TC = getToolChain();
  ArgStringList CmdArgs;

  CmdArgs.push_back("-o");
  CmdArgs.push_back(Output.getFilename());

  Args.addAllArgs(CmdArgs, {options::OPT_L, options::OPT_u});
  TC.AddFilePathLibArgs(Args, CmdArgs);
  AddLinkerInputs(TC, Inputs, Args, CmdArgs, JA);

  if (!Args.hasArg(options::OPT_nostdlib, options::OPT_nodefaultlibs)) {
    if (TC.ShouldLinkCXXStdlib(Args))
      TC.AddCXXStdlibLibArgs(Args, CmdArgs);
    CmdArgs.push_back("-lc");
  }

  C.addCommand(std::make_unique<Command>(
      JA, *this, ResponseFileSupport::AtFileCurCP(),
      Args.MakeArgString(TC.GetLinkerPath()), CmdArgs, Inputs, Output));
}
