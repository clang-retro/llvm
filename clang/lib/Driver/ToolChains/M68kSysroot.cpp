//===--- M68kSysroot.cpp - 68k systems with a clang-retro sysroot ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "M68kSysroot.h"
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

/// Adds the driver directory to the program paths and the sysroot's lib
/// directory to the file paths. With C++ exceptions, lib/eh (libc++ and
/// libc++abi built with exceptions, and libunwind) comes first.
M68kSysroot::M68kSysroot(const Driver &D, const llvm::Triple &Triple,
                         const ArgList &Args, llvm::StringRef DefaultSysRoot)
    : ToolChain(D, Triple, Args), DefaultSysRoot(DefaultSysRoot) {
  getProgramPaths().push_back(getDriver().Dir);
  SmallString<128> LibDir(computeSysRoot());
  llvm::sys::path::append(LibDir, "lib");
  if (hasCXXExceptions(Args)) {
    SmallString<128> EHDir(LibDir);
    llvm::sys::path::append(EHDir, "eh");
    getFilePaths().push_back(std::string(EHDir));
  }
  getFilePaths().push_back(std::string(LibDir));
}

/// Returns --sysroot, or else <bin>/../<DefaultSysRoot>.
std::string M68kSysroot::computeSysRoot() const {
  if (!getDriver().SysRoot.empty())
    return getDriver().SysRoot;
  SmallString<128> Dir(getDriver().Dir);
  llvm::sys::path::append(Dir, "..", DefaultSysRoot);
  return std::string(Dir);
}

/// Adds the clang resource headers, then the sysroot headers.
void M68kSysroot::AddClangSystemIncludeArgs(const ArgList &DriverArgs,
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
}

/// Adds the libc++ headers from the sysroot.
void M68kSysroot::AddClangCXXStdlibIncludeArgs(const ArgList &DriverArgs,
                                               ArgStringList &CC1Args) const {
  if (DriverArgs.hasArg(options::OPT_nostdinc, options::OPT_nostdlibinc,
                        options::OPT_nostdincxx))
    return;
  SmallString<128> Dir(computeSysRoot());
  llvm::sys::path::append(Dir, "include", "c++", "v1");
  addSystemInclude(DriverArgs, CC1Args, Dir);
}

/// Returns true if the last exceptions option turns C++ exceptions on, or
/// if there is none and they are on by default (all but OS-9).
bool M68kSysroot::hasCXXExceptions(const ArgList &Args) const {
  const Arg *EH = Args.getLastArg(
      options::OPT_fcxx_exceptions, options::OPT_fno_cxx_exceptions,
      options::OPT_fexceptions, options::OPT_fno_exceptions);
  if (!EH)
    return !getTriple().isOSOS9();
  return EH->getOption().matches(options::OPT_fexceptions) ||
         EH->getOption().matches(options::OPT_fcxx_exceptions);
}

/// Adds -T NAME from the sysroot, if it is there and there is no -T.
void M68kSysroot::addLinkerScript(const ArgList &Args, ArgStringList &CmdArgs,
                                  llvm::StringRef Name) const {
  if (Args.hasArg(options::OPT_T))
    return;
  std::string Script = GetFilePath(Name.str().c_str());
  if (Script == Name)
    return;
  CmdArgs.push_back("-T");
  CmdArgs.push_back(Args.MakeArgString(Script));
}

/// Adds the C++ libraries, then libc, SYSLIB and the builtins in a group.
void M68kSysroot::addDefaultLibs(const ArgList &Args, ArgStringList &CmdArgs,
                                 llvm::StringRef SysLib) const {
  if (Args.hasArg(options::OPT_nostdlib, options::OPT_nodefaultlibs))
    return;
  // libc++ needs libc++abi, and with exceptions libunwind.
  if (getDriver().CCCIsCXX() && ShouldLinkCXXStdlib(Args)) {
    AddCXXStdlibLibArgs(Args, CmdArgs);
    CmdArgs.push_back("-lc++abi");
    if (hasCXXExceptions(Args))
      CmdArgs.push_back("-lunwind");
  }
  CmdArgs.push_back("--start-group");
  CmdArgs.push_back("-lc");
  // The system library is optional: a sysroot without it still links
  // programs that make no system calls of their own.
  std::string Lib = ("lib" + SysLib + ".a").str();
  if (GetFilePath(Lib.c_str()) != Lib)
    CmdArgs.push_back(Args.MakeArgString("-l" + SysLib));
  // The builtins from the resource directory, or else from the sysroot,
  // where the clang-retro package puts them.
  std::string RT = getCompilerRT(Args, "builtins");
  if (!getVFS().exists(RT))
    RT = GetFilePath("libclang_rt.builtins.a");
  if (getVFS().exists(RT))
    CmdArgs.push_back(Args.MakeArgString(RT));
  CmdArgs.push_back("--end-group");
}

/// Adds the ld.lld job, then the job of the converter.
void m68ksysroot::Linker::ConstructJob(Compilation &C, const JobAction &JA,
                                       const InputInfo &Output,
                                       const InputInfoList &Inputs,
                                       const ArgList &Args,
                                       const char *LinkingOutput) const {
  const auto &TC = static_cast<const M68kSysroot &>(getToolChain());
  const Driver &D = TC.getDriver();
  ArgStringList CmdArgs;

  // The ELF file is temporary, except with -r.
  bool Relocatable = Args.hasArg(options::OPT_r);
  const char *ElfOut = Output.getFilename();
  if (!Relocatable) {
    std::string Tmp =
        D.GetTemporaryPath(llvm::sys::path::stem(Output.getFilename()), "elf");
    ElfOut = C.addTempFile(Args.MakeArgString(Tmp));
  }

  CmdArgs.push_back("-m");
  CmdArgs.push_back("m68kelf");
  if (Relocatable) {
    CmdArgs.push_back("-r");
  } else {
    CmdArgs.push_back("-static");
    CmdArgs.push_back("--emit-relocs");
    if (Config.NoROSegment)
      CmdArgs.push_back("--no-rosegment");
    CmdArgs.push_back("-z");
    CmdArgs.push_back("norelro");
    CmdArgs.push_back("--build-id=none");
    if (Config.GCSections)
      CmdArgs.push_back("--gc-sections");
    CmdArgs.push_back("-e");
    CmdArgs.push_back("_start");
    TC.addLinkerScript(Args, CmdArgs, Config.Script);
  }
  CmdArgs.push_back("-o");
  CmdArgs.push_back(ElfOut);

  // The startup code comes first: each system starts the program at the
  // first byte of its code.
  if (!Relocatable &&
      !Args.hasArg(options::OPT_nostdlib, options::OPT_nostartfiles))
    CmdArgs.push_back(Args.MakeArgString(TC.GetFilePath("crt0.o")));

  // -s goes to the converter (no --symbols), not to ld.lld: --strip-all
  // would remove the relocations that the converter needs.
  Args.addAllArgs(CmdArgs, {options::OPT_L, options::OPT_u,
                            options::OPT_T_Group, options::OPT_t});
  TC.AddFilePathLibArgs(Args, CmdArgs);
  AddLinkerInputs(TC, Inputs, Args, CmdArgs, JA);
  if (!Relocatable)
    TC.addDefaultLibs(Args, CmdArgs, Config.SysLib);

  C.addCommand(std::make_unique<Command>(
      JA, *this, ResponseFileSupport::AtFileCurCP(),
      Args.MakeArgString(TC.GetLinkerPath()), CmdArgs, Inputs, Output));

  if (Relocatable)
    return;

  ArgStringList ConvArgs;
  ConvArgs.push_back(ElfOut);
  ConvArgs.push_back("-o");
  ConvArgs.push_back(Output.getFilename());
  if (Config.ConverterSymbols && !Args.hasArg(options::OPT_s))
    ConvArgs.push_back("--symbols");
  C.addCommand(std::make_unique<Command>(
      JA, *this, ResponseFileSupport::None(),
      Args.MakeArgString(TC.GetProgramPath(Config.Converter)), ConvArgs,
      Inputs, Output));
}
