//===--- NeXTSTEP.cpp - NeXTSTEP ToolChain ----------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "NeXTSTEP.h"
#include "clang/Basic/ObjCRuntime.h"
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

/// Make the toolchain and add the library directories of the sysroot.
NeXTSTEP::NeXTSTEP(const Driver &D, const llvm::Triple &Triple,
                   const ArgList &Args)
    : ToolChain(D, Triple, Args) {
  getProgramPaths().push_back(getDriver().Dir);
  std::string SysRoot = computeSysRoot();
  for (const char *Prefix : {"usr", ""}) {
    SmallString<128> Dir(SysRoot);
    llvm::sys::path::append(Dir, Prefix, "lib");
    // ld_classic warns about each -L directory that does not exist.
    if (getVFS().exists(Dir))
      getFilePaths().push_back(std::string(Dir));
  }
}

/// Return the sysroot: --sysroot, or else <bin>/../<triple>, where the
/// triple has no OS version (m68k-next-nextstep, i386-next-nextstep).
std::string NeXTSTEP::computeSysRoot() const {
  if (!getDriver().SysRoot.empty())
    return getDriver().SysRoot;
  SmallString<128> Dir(getDriver().Dir);
  std::string Name = (getTriple().getArchName() + "-next-nextstep").str();
  if (getTriple().getArch() == llvm::Triple::x86)
    Name = "i386-next-nextstep";
  llvm::sys::path::append(Dir, "..", Name);
  return std::string(Dir);
}

/// Return the -arch name that ld_classic knows for the target.
const char *NeXTSTEP::getLinkerArchName() const {
  if (getTriple().getArch() == llvm::Triple::m68k)
    return "m68k";
  return "i386";
}

/// Use NeXT's run time: the fragile ABI of Mac OS X 10.0, which keeps the
/// classes in the __OBJC segment.
ObjCRuntime NeXTSTEP::getDefaultObjCRuntime(bool isNonFragile) const {
  return ObjCRuntime(ObjCRuntime::FragileMacOSX, VersionTuple(10, 0));
}

/// Add the resource directory and the sysroot's usr/include.
void NeXTSTEP::AddClangSystemIncludeArgs(const ArgList &DriverArgs,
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
  llvm::sys::path::append(Dir, "usr", "include");
  addSystemInclude(DriverArgs, CC1Args, Dir);
}

/// Add the sysroot's libc++ headers.
void NeXTSTEP::AddClangCXXStdlibIncludeArgs(const ArgList &DriverArgs,
                                            ArgStringList &CC1Args) const {
  if (DriverArgs.hasArg(options::OPT_nostdinc, options::OPT_nostdlibinc,
                        options::OPT_nostdincxx))
    return;
  SmallString<128> Dir(computeSysRoot());
  llvm::sys::path::append(Dir, "usr", "include", "c++", "v1");
  addSystemInclude(DriverArgs, CC1Args, Dir);
}

/// Add the C++ libraries. The sysroot's libc++.a also holds libc++abi and
/// libunwind, because ld_classic reads each archive one time, in order.
/// For the same reason, libc++experimental.a, which calls into libc++,
/// comes first.
void NeXTSTEP::AddCXXStdlibLibArgs(const ArgList &Args,
                                   ArgStringList &CmdArgs) const {
  if (GetCXXStdlibType(Args) != ToolChain::CST_Libcxx) {
    ToolChain::AddCXXStdlibLibArgs(Args, CmdArgs);
    return;
  }
  if (Args.hasArg(options::OPT_fexperimental_library))
    CmdArgs.push_back("-lc++experimental");
  CmdArgs.push_back("-lc++");
}

/// Make the ld_classic link job builder.
Tool *NeXTSTEP::buildLinker() const {
  return new tools::nextstep::Linker(*this);
}

/// Link a static Mach-O program (MH_EXECUTE) with ld_classic: crt0.o, the
/// inputs, libc and the compiler-rt builtins. -r makes a relocatable object
/// instead.
void nextstep::Linker::ConstructJob(Compilation &C, const JobAction &JA,
                                    const InputInfo &Output,
                                    const InputInfoList &Inputs,
                                    const ArgList &Args,
                                    const char *LinkingOutput) const {
  const auto &TC = static_cast<const toolchains::NeXTSTEP &>(getToolChain());
  ArgStringList CmdArgs;

  bool Relocatable = Args.hasArg(options::OPT_r);

  CmdArgs.push_back("-arch");
  CmdArgs.push_back(TC.getLinkerArchName());
  if (Relocatable) {
    CmdArgs.push_back("-r");
  } else {
    // No dyld: NeXTSTEP 3 has none, and the SDK's libraries are static
    // archives. (Programs that use NeXT's shared libraries link against
    // their target archives, which ld_classic also reads in this mode.)
    CmdArgs.push_back("-static");
    // The run-time start of every program is the "start" symbol of crt0.o.
    CmdArgs.push_back("-e");
    CmdArgs.push_back("start");
  }
  CmdArgs.push_back("-o");
  CmdArgs.push_back(Output.getFilename());

  bool StartFiles = !Relocatable && !Args.hasArg(options::OPT_nostdlib,
                                                 options::OPT_nostartfiles);
  if (StartFiles)
    CmdArgs.push_back(Args.MakeArgString(TC.GetFilePath("crt0.o")));

  Args.addAllArgs(CmdArgs, {options::OPT_L, options::OPT_u, options::OPT_s,
                            options::OPT_t, options::OPT_e});
  TC.AddFilePathLibArgs(Args, CmdArgs);
  AddLinkerInputs(TC, Inputs, Args, CmdArgs, JA);

  if (!Relocatable &&
      !Args.hasArg(options::OPT_nostdlib, options::OPT_nodefaultlibs)) {
    if (getToolChain().getDriver().CCCIsCXX() && TC.ShouldLinkCXXStdlib(Args))
      TC.AddCXXStdlibLibArgs(Args, CmdArgs);
    // ld_classic searches each archive once, in order, so name libc twice
    // around the builtins, which call memcpy and abort.
    CmdArgs.push_back("-lc");
    // The builtins from the resource directory, or else from the sysroot,
    // where the clang-retro package puts them.
    std::string RT = TC.getCompilerRT(Args, "builtins");
    if (!TC.getVFS().exists(RT))
      RT = TC.GetFilePath("libclang_rt.builtins.a");
    if (TC.getVFS().exists(RT)) {
      CmdArgs.push_back(Args.MakeArgString(RT));
      CmdArgs.push_back("-lc");
    }
  }

  C.addCommand(std::make_unique<Command>(
      JA, *this, ResponseFileSupport::None(),
      Args.MakeArgString(TC.GetLinkerPath()), CmdArgs, Inputs, Output));
}
