//===--- OS9.cpp - OS-9/68K and CD-i ToolChain ------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "OS9.h"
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

/// Returns true if the arguments turn C++ exceptions on (they are off by
/// default on OS-9).
static bool hasCXXExceptions(const ArgList &Args) {
  const Arg *EH = Args.getLastArg(
      options::OPT_fcxx_exceptions, options::OPT_fno_cxx_exceptions,
      options::OPT_fexceptions, options::OPT_fno_exceptions);
  return EH && (EH->getOption().matches(options::OPT_fexceptions) ||
                EH->getOption().matches(options::OPT_fcxx_exceptions));
}

/// Adds the driver directory to the program paths and the sysroot's lib
/// directory to the file paths. With C++ exceptions, lib/eh (libc++ and
/// libc++abi built with exceptions, and libunwind) comes first.
OS9::OS9(const Driver &D, const llvm::Triple &Triple, const ArgList &Args)
    : ToolChain(D, Triple, Args) {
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

/// Returns --sysroot, or else <bin>/../m68k-cdi for the CD-i and
/// <bin>/../m68k-os9 for other OS-9 systems.
std::string OS9::computeSysRoot() const {
  if (!getDriver().SysRoot.empty())
    return getDriver().SysRoot;
  SmallString<128> Dir(getDriver().Dir);
  llvm::sys::path::append(Dir, "..",
                          getTriple().isOSCDi() ? "m68k-cdi" : "m68k-os9");
  return std::string(Dir);
}

/// Adds the clang resource headers, then the sysroot headers.
void OS9::AddClangSystemIncludeArgs(const ArgList &DriverArgs,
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
void OS9::AddClangCXXStdlibIncludeArgs(const ArgList &DriverArgs,
                                       ArgStringList &CC1Args) const {
  if (DriverArgs.hasArg(options::OPT_nostdinc, options::OPT_nostdlibinc,
                        options::OPT_nostdincxx))
    return;
  SmallString<128> Dir(computeSysRoot());
  llvm::sys::path::append(Dir, "include", "c++", "v1");
  addSystemInclude(DriverArgs, CC1Args, Dir);
}

/// Returns the linker tool, which also runs llvm-elf2os9.
Tool *OS9::buildLinker() const { return new tools::os9::Linker(*this); }

/// Links the program to an m68k ELF file with ld.lld, then turns the ELF
/// file into an OS-9 program module with llvm-elf2os9.
void os9::Linker::ConstructJob(Compilation &C, const JobAction &JA,
                               const InputInfo &Output,
                               const InputInfoList &Inputs, const ArgList &Args,
                               const char *LinkingOutput) const {
  const ToolChain &TC = getToolChain();
  const Driver &D = TC.getDriver();
  ArgStringList CmdArgs;

  // Link to an m68k ELF program, keeping its relocations (--emit-relocs) so
  // llvm-elf2os9 can find the addresses that the kernel must relocate. -r
  // stops at the ELF file.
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
    CmdArgs.push_back("-z");
    CmdArgs.push_back("norelro");
    CmdArgs.push_back("--build-id=none");
    // Leave out the functions and data nothing uses: a CD-i has 1M of RAM.
    CmdArgs.push_back("--gc-sections");
    CmdArgs.push_back("-e");
    CmdArgs.push_back("_start");
    // The module (header, code and constants) and the data area are two
    // address spaces, so the layout comes from a linker script: the code
    // after room for the module header, and the data from address 0.
    if (!Args.hasArg(options::OPT_T)) {
      std::string Script = TC.GetFilePath("os9.ld");
      if (Script != "os9.ld") {
        CmdArgs.push_back("-T");
        CmdArgs.push_back(Args.MakeArgString(Script));
      }
    }
  }
  CmdArgs.push_back("-o");
  CmdArgs.push_back(ElfOut);

  if (!Relocatable &&
      !Args.hasArg(options::OPT_nostdlib, options::OPT_nostartfiles))
    CmdArgs.push_back(Args.MakeArgString(TC.GetFilePath("crt0.o")));

  Args.addAllArgs(CmdArgs,
                  {options::OPT_L, options::OPT_u, options::OPT_T_Group,
                   options::OPT_s, options::OPT_t});
  TC.AddFilePathLibArgs(Args, CmdArgs);
  AddLinkerInputs(TC, Inputs, Args, CmdArgs, JA);

  if (!Relocatable &&
      !Args.hasArg(options::OPT_nostdlib, options::OPT_nodefaultlibs)) {
    // libc++ needs libc++abi, and with exceptions libunwind.
    if (D.CCCIsCXX() && TC.ShouldLinkCXXStdlib(Args)) {
      TC.AddCXXStdlibLibArgs(Args, CmdArgs);
      CmdArgs.push_back("-lc++abi");
      if (hasCXXExceptions(Args))
        CmdArgs.push_back("-lunwind");
    }
    CmdArgs.push_back("--start-group");
    CmdArgs.push_back("-lc");
    // The CD-i libraries, from cdi-sdk; a sysroot without them still links
    // programs that only use the OS-9 calls.
    std::string Cdi = TC.GetFilePath("libcdi.a");
    if (Cdi != "libcdi.a")
      CmdArgs.push_back("-lcdi");
    // The builtins from the resource directory, or else from the sysroot,
    // where the clang-retro package puts them.
    std::string RT = TC.getCompilerRT(Args, "builtins");
    if (!TC.getVFS().exists(RT))
      RT = TC.GetFilePath("libclang_rt.builtins.a");
    if (TC.getVFS().exists(RT))
      CmdArgs.push_back(Args.MakeArgString(RT));
    CmdArgs.push_back("--end-group");
  }

  C.addCommand(std::make_unique<Command>(
      JA, *this, ResponseFileSupport::AtFileCurCP(),
      Args.MakeArgString(TC.GetLinkerPath()), CmdArgs, Inputs, Output));

  if (Relocatable)
    return;

  // The module name is the output file name, as OS-9 finds a program on
  // disk by the name of its module.
  ArgStringList ModArgs;
  ModArgs.push_back(ElfOut);
  ModArgs.push_back("-o");
  ModArgs.push_back(Output.getFilename());
  C.addCommand(std::make_unique<Command>(
      JA, *this, ResponseFileSupport::None(),
      Args.MakeArgString(TC.GetProgramPath("llvm-elf2os9")), ModArgs, Inputs,
      Output));
}
