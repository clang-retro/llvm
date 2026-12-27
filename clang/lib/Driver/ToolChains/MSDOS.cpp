//===--- MSDOS.cpp - 16-bit DOS ToolChain Implementations -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MSDOS.h"
#include "Arch/X86.h"
#include "clang/Driver/CommonArgs.h"
#include "clang/Driver/Compilation.h"
#include "clang/Driver/Driver.h"
#include "clang/Driver/InputInfo.h"
#include "clang/Frontend/CompilerInvocation.h"
#include "clang/Options/Options.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"

using namespace clang::driver;
using namespace clang::driver::toolchains;
using namespace clang::driver::tools;
using namespace clang::driver::tools::watcom;
using namespace clang;
using namespace llvm::opt;

MSDOS::MSDOS(const Driver &D, const llvm::Triple &Triple, const ArgList &Args)
    : ToolChain(D, Triple, Args),
      MemoryModel(x86::getI8086MemoryModel(D, Args).str()) {
  getProgramPaths().push_back(getDriver().Dir);

  // Windows and OS/2 run in protected mode, where segment arithmetic does
  // not work: the huge models are out, and a .COM program is a DOS thing.
  if ((Triple.isOSWin16() || Triple.isOSOS2()) &&
      (MemoryModel == "tiny" || StringRef(MemoryModel).starts_with("huge")))
    D.Diag(diag::err_drv_unsupported_option_argument_for_target)
        << "-mcmodel=" << MemoryModel << Triple.str();
  // CP/M-86 1.1 cannot fix up segment addresses in a program, so a CMD
  // file is the 8080 model (tiny: code and data in one 64 KiB group) or the
  // small model (a code group and a data group).
  if (Triple.isOSCPM() && MemoryModel != "tiny" && MemoryModel != "small")
    D.Diag(diag::err_drv_unsupported_option_argument_for_target)
        << "-mcmodel=" << MemoryModel << Triple.str();

  // Libraries for the memory model first, then shared ones. Windows
  // libraries are in lib/win16, OS/2 1.x ones in lib/os2.
  SmallString<128> LibDir(computeSysRoot());
  llvm::sys::path::append(LibDir, "lib");
  if (Triple.isOSWin16())
    llvm::sys::path::append(LibDir, "win16");
  else if (Triple.isOSOS2())
    llvm::sys::path::append(LibDir, "os2");
  SmallString<128> ModelDir(LibDir);
  llvm::sys::path::append(ModelDir, MemoryModel);
  // With C++ exceptions (off by default), libc++ and libc++abi built with
  // them, and the unwinder, come from <model>/eh.
  const Arg *EH = Args.getLastArg(
      options::OPT_fcxx_exceptions, options::OPT_fno_cxx_exceptions,
      options::OPT_fexceptions, options::OPT_fno_exceptions);
  bool WithEH = EH && (EH->getOption().matches(options::OPT_fexceptions) ||
                       EH->getOption().matches(options::OPT_fcxx_exceptions));
  // A Windows or OS/2 DLL in the small or medium model links the libraries
  // built with -mwindows-dll, from <model>/dll, and with exceptions from
  // <model>/dll/eh before them. The libraries of <model>/eh do not work
  // in such a DLL.
  bool NearDLL = (Triple.isOSWin16() || Triple.isOSOS2()) &&
                 (MemoryModel == "small" || MemoryModel == "medium") &&
                 Args.hasArg(options::OPT_shared, options::OPT_mwindows_dll);
  if (NearDLL) {
    SmallString<128> DLLDir(ModelDir);
    llvm::sys::path::append(DLLDir, "dll");
    if (WithEH) {
      SmallString<128> DLLEHDir(DLLDir);
      llvm::sys::path::append(DLLEHDir, "eh");
      getFilePaths().push_back(std::string(DLLEHDir));
    }
    getFilePaths().push_back(std::string(DLLDir));
  } else if (WithEH) {
    SmallString<128> EHDir(ModelDir);
    llvm::sys::path::append(EHDir, "eh");
    getFilePaths().push_back(std::string(EHDir));
  }
  getFilePaths().push_back(std::string(ModelDir));
  getFilePaths().push_back(std::string(LibDir));
}

std::string MSDOS::computeSysRoot() const {
  if (!getDriver().SysRoot.empty())
    return getDriver().SysRoot;
  SmallString<128> Dir(getDriver().Dir);
  llvm::sys::path::append(Dir, "..",
                          getTriple().isOSCPM() ? "i8086-cpm" : "i8086-msdos");
  return std::string(Dir);
}

void MSDOS::AddClangSystemIncludeArgs(const ArgList &DriverArgs,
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

void MSDOS::AddClangCXXStdlibIncludeArgs(const ArgList &DriverArgs,
                                         ArgStringList &CC1Args) const {
  if (DriverArgs.hasArg(options::OPT_nostdinc, options::OPT_nostdlibinc,
                        options::OPT_nostdincxx))
    return;
  // libc++ in <sysroot>/include/c++/v1, as on other bare targets.
  SmallString<128> Dir(computeSysRoot());
  llvm::sys::path::append(Dir, "include", "c++", "v1");
  addSystemInclude(DriverArgs, CC1Args, Dir);
}

Tool *MSDOS::buildLinker() const { return new tools::msdos::Linker(*this); }

/// Watcom linkers join their arguments into one directive string, so a file
/// name with spaces or commas must be quoted.
const char *tools::watcom::quoteName(const ArgList &Args, StringRef Name) {
  if (Name.find_first_of(" ,=") == StringRef::npos)
    return Args.MakeArgString(Name);
  return Args.MakeArgString("'" + Name + "'");
}

/// Find the Watcom linker that useLLD() did not select lld for: --ld-path=,
/// then -fuse-ld=<name> (wlink, jwlink or a path), then wlink or jwlink on
/// the program path.
std::string tools::watcom::getLinkerPath(const ToolChain &TC,
                                         const ArgList &Args) {
  if (Args.hasArg(options::OPT_ld_path_EQ))
    return TC.GetLinkerPath();
  if (const Arg *A = Args.getLastArg(options::OPT_fuse_ld_EQ)) {
    StringRef Name = A->getValue();
    if (llvm::sys::path::has_parent_path(Name))
      return std::string(Name);
    return TC.GetProgramPath(Args.MakeArgString(Name));
  }
  for (const char *Name : {"wlink", "jwlink"}) {
    std::string Path = TC.GetProgramPath(Name);
    if (llvm::sys::fs::can_execute(Path))
      return Path;
  }
  return TC.GetProgramPath("wlink");
}

/// Find a library given with -l<name> or used by default: <name>.lib,
/// lib<name>.a or lib<name>.lib in the library paths.
std::optional<std::string> tools::watcom::findLibrary(const ToolChain &TC,
                                                      const ArgList &Args,
                                                      StringRef Name) {
  SmallVector<std::string, 8> Dirs;
  for (const Arg *A : Args.filtered(options::OPT_L))
    Dirs.push_back(A->getValue());
  for (const std::string &Dir : TC.getFilePaths())
    Dirs.push_back(Dir);
  for (const std::string &Dir : Dirs)
    for (const std::string &File :
         {(Name + ".lib").str(), ("lib" + Name + ".a").str(),
          ("lib" + Name + ".lib").str()}) {
      SmallString<128> Path(Dir);
      llvm::sys::path::append(Path, File);
      if (llvm::sys::fs::exists(Path))
        return std::string(Path);
    }
  return std::nullopt;
}

namespace {
/// One input of a link, in command-line order.
struct LinkInput {
  enum KindType {
    Object,    ///< An object file.
    Library,   ///< A library, found in the library paths or as named.
    Resource,  ///< A .res file (16-bit Windows).
    LinkerArg, ///< An argument from -Wl, or -Xlinker, passed as it is.
  };
  KindType Kind;
  const char *Value;
};
} // namespace

/// Collect the inputs of a link, in the order the linker takes them: the
/// startup code, the inputs and -l libraries, then the default libraries.
///
/// \param TC     The toolchain.
/// \param Args   The driver arguments.
/// \param Inputs The inputs of the link job.
/// \param IsDLL  True for a Windows or OS/2 DLL, which starts with
///               libentry.obj instead of crt0.obj.
static SmallVector<LinkInput, 16> collectLinkInputs(const toolchains::MSDOS &TC,
                                                    const ArgList &Args,
                                                    const InputInfoList &Inputs,
                                                    bool IsDLL) {
  SmallVector<LinkInput, 16> Result;
  bool Win16 = TC.getTriple().isOSWin16();

  // The startup code goes first, so that its segments set the order.
  if (!Args.hasArg(options::OPT_nostdlib, options::OPT_nostartfiles)) {
    Result.push_back({LinkInput::Object,
                      Args.MakeArgString(TC.GetFilePath(IsDLL ? "libentry.obj"
                                                              : "crt0.obj"))});
    // -mquickwin: a window for the standard input, output and error of a
    // Windows program with main(), from win16-sdk's quickwin.obj.
    if (Win16 && !IsDLL && Args.hasArg(options::OPT_mquickwin))
      Result.push_back({LinkInput::Object,
                        Args.MakeArgString(TC.GetFilePath("quickwin.obj"))});
  }

  for (const InputInfo &II : Inputs) {
    if (II.isFilename()) {
      StringRef Ext = llvm::sys::path::extension(II.getFilename());
      // A Windows program or DLL takes its resources from one .res file
      // (llvm-rc -win16).
      if (Win16 && Ext.equals_insensitive(".res"))
        Result.push_back({LinkInput::Resource, II.getFilename()});
      else if (Ext.equals_insensitive(".a") || Ext.equals_insensitive(".lib"))
        Result.push_back({LinkInput::Library, II.getFilename()});
      else
        Result.push_back({LinkInput::Object, II.getFilename()});
      continue;
    }
    if (!II.isInputArg())
      continue;
    const Arg &A = II.getInputArg();
    if (A.getOption().matches(options::OPT_l)) {
      StringRef Name = A.getValue();
      std::optional<std::string> Path = findLibrary(TC, Args, Name);
      Result.push_back(
          {LinkInput::Library, Args.MakeArgString(Path ? *Path : Name)});
      continue;
    }
    // -Wl, and -Xlinker values go to the linker as they are.
    ArgStringList Rendered;
    A.renderAsInput(Args, Rendered);
    for (const char *Value : Rendered)
      Result.push_back({LinkInput::LinkerArg, Value});
  }

  // Default libraries are linked when the sysroot has them.
  if (!Args.hasArg(options::OPT_nostdlib, options::OPT_nodefaultlibs)) {
    // C++ programs also get libc++, libc++abi and its unwinder.
    SmallVector<StringRef, 6> Names;
    if (TC.ShouldLinkCXXStdlib(Args)) {
      // -fexperimental-library: the time zone database and the other
      // experimental parts of libc++.
      if (Args.hasArg(options::OPT_fexperimental_library))
        Names.push_back("c++experimental");
      Names.append({"c++", "c++abi", "unwind"});
    }
    Names.append({"c", "clang_rt.builtins"});
    for (StringRef Name : Names)
      if (std::optional<std::string> Path = findLibrary(TC, Args, Name))
        Result.push_back({LinkInput::Library, Args.MakeArgString(*Path)});
  }
  return Result;
}

/// lld (omf-ld) is the default linker. --ld-path= or -fuse-ld= that names
/// a Watcom linker (wlink, or JWlink) selects it: it takes directives.
bool tools::watcom::useLLD(const ArgList &Args) {
  auto IsWatcom = [](StringRef Path) {
    StringRef Name = llvm::sys::path::stem(Path);
    return Name.equals_insensitive("wlink") ||
           Name.equals_insensitive("jwlink");
  };
  if (const Arg *A = Args.getLastArg(options::OPT_ld_path_EQ))
    return !IsWatcom(A->getValue());
  if (const Arg *A = Args.getLastArg(options::OPT_fuse_ld_EQ))
    return !IsWatcom(A->getValue());
  return true;
}

std::string tools::watcom::getLLDPath(const ToolChain &TC,
                                      const ArgList &Args) {
  if (Args.hasArg(options::OPT_ld_path_EQ))
    return TC.GetLinkerPath();
  StringRef Name = Args.getLastArgValue(options::OPT_fuse_ld_EQ);
  if (llvm::sys::path::has_parent_path(Name))
    return Name.str();
  return TC.GetProgramPath("omf-ld");
}

void tools::watcom::addLLDInputs(const ToolChain &TC, const ArgList &Args,
                                 const InputInfoList &Inputs,
                                 ArgStringList &CmdArgs) {
  for (const InputInfo &II : Inputs) {
    if (II.isFilename()) {
      CmdArgs.push_back(II.getFilename());
      continue;
    }
    if (!II.isInputArg())
      continue;
    const Arg &A = II.getInputArg();
    if (A.getOption().matches(options::OPT_l)) {
      if (std::optional<std::string> Path = findLibrary(TC, Args, A.getValue()))
        CmdArgs.push_back(Args.MakeArgString(*Path));
      else
        CmdArgs.push_back(Args.MakeArgString("-l" + Twine(A.getValue())));
      continue;
    }
    A.renderAsInput(Args, CmdArgs);
  }
}

void tools::watcom::addLLDLTOOptions(const ToolChain &TC, const ArgList &Args,
                                     ArgStringList &CmdArgs) {
  const Driver &D = TC.getDriver();
  if (TC.getLTOMode(Args) == LTOK_None)
    return;
  std::string CPU = getCPUName(D, Args, TC.getTriple());
  if (!CPU.empty())
    CmdArgs.push_back(Args.MakeArgString("-plugin-opt=mcpu=" + CPU));
  if (Args.getLastArg(options::OPT_O_Group)) {
    unsigned Level = getOptimizationLevel(Args, InputKind(), D.getDiags());
    CmdArgs.push_back(Args.MakeArgString("-plugin-opt=O" + Twine(Level)));
  }
}

/// Add the job that makes a CP/M-86 CMD file from the linker's .COM or .EXE
/// file.
static void addCMDFileJob(Compilation &C, const JobAction &JA, const Tool &T,
                          const char *LinkOut, const InputInfo &Output,
                          const InputInfoList &Inputs, const ArgList &Args) {
  ArgStringList CmdFileArgs;
  CmdFileArgs.push_back(LinkOut);
  CmdFileArgs.push_back("-o");
  CmdFileArgs.push_back(Output.getFilename());
  C.addCommand(std::make_unique<Command>(
      JA, T, ResponseFileSupport::None(),
      Args.MakeArgString(T.getToolChain().GetProgramPath("llvm-exe2cmd")),
      CmdFileArgs, Inputs, Output));
}

void msdos::Linker::ConstructJob(Compilation &C, const JobAction &JA,
                                 const InputInfo &Output,
                                 const InputInfoList &Inputs,
                                 const ArgList &Args,
                                 const char *LinkingOutput) const {
  const auto &TC = static_cast<const toolchains::MSDOS &>(getToolChain());
  ArgStringList CmdArgs;

  // The tiny model gives a .COM program, the others an MZ executable. For
  // Windows and OS/2 1.x, an NE program, or a DLL with -shared. For CP/M-86
  // the linker writes a .COM or .EXE file, which llvm-exe2cmd then makes a
  // CMD file: the 8080 model from a .COM file, the small model from an
  // .EXE file.
  bool CPM = TC.getTriple().isOSCPM();
  bool Win16 = TC.getTriple().isOSWin16();
  bool OS2 = TC.getTriple().isOSOS2();
  bool IsDLL = (Win16 || OS2) && Args.hasArg(options::OPT_shared);
  bool IsCOM = !Win16 && !OS2 && TC.getMemoryModel() == "tiny";
  const char *LinkOut = Output.getFilename();
  if (CPM) {
    std::string Tmp = TC.getDriver().GetTemporaryPath(
        llvm::sys::path::stem(Output.getFilename()), IsCOM ? "com" : "exe");
    LinkOut = C.addTempFile(Args.MakeArgString(Tmp));
  }
  assert(Output.isFilename() && "unexpected linker output");
  SmallVector<LinkInput, 16> LinkInputs =
      collectLinkInputs(TC, Args, Inputs, IsDLL);

  // The import directives of the system DLLs, which both linkers read: for
  // Windows, those of the Windows version of the triple.
  auto addImportList = [&] {
    if (Args.hasArg(options::OPT_nostdlib, options::OPT_nodefaultlibs))
      return;
    // The OS/2 1.x API: import directives for DOSCALLS, VIOCALLS, KBDCALLS,
    // MOUCALLS and the Presentation Manager.
    if (OS2) {
      std::string Imports = TC.GetFilePath("os2.lnk");
      if (llvm::sys::fs::exists(Imports))
        CmdArgs.push_back(Args.MakeArgString("@" + Imports));
    }
    // The Windows API: import directives for KERNEL, USER and GDI. The
    // linker keeps only the imports that are used. A program for Windows
    // 1.x, 2.x or 3.0 gets the functions that version has, so that it
    // cannot call one that came later (it would then fail to load), and
    // gets them where that version has them.
    if (Win16) {
      VersionTuple Version = TC.getTriple().getOSVersion();
      const char *List = "windows.lnk";
      if (!Version.empty() && Version < VersionTuple(2))
        List = "windows100.lnk";
      else if (!Version.empty() && Version < VersionTuple(3))
        List = "windows200.lnk";
      else if (!Version.empty() && Version < VersionTuple(3, 10))
        List = "windows300.lnk";
      std::string Imports = TC.GetFilePath(List);
      if (!llvm::sys::fs::exists(Imports))
        Imports = TC.GetFilePath("windows.lnk");
      if (llvm::sys::fs::exists(Imports))
        CmdArgs.push_back(Args.MakeArgString("@" + Imports));
    }
  };

  // The NE settings that both linkers get. Windows grows the local heap
  // (LocalAlloc, and malloc in the near data models) from the heap size. A
  // DLL runs on its caller's stack. A Windows version in the triple, as in
  // i8086-pc-win162.03, goes in the header as the expected version; Windows
  // refuses a program that expects a newer one. Windows 1.x, 2.x and 3.0 in
  // real mode move segments without updating the segment addresses in other
  // segments, so for them the code is fixed in memory, and so is the data
  // when far pointers or code can hold its address. Windows 3.1 and later
  // only run in protected mode, which is all the default build supports:
  // the header says so, and Windows 3.0 then refuses to run the program in
  // real mode. OS/2 1.x programs run in protected mode only (they are not
  // Family API programs, which DOS can run too).
  VersionTuple WinVersion =
      Win16 ? TC.getTriple().getOSVersion() : VersionTuple();
  bool RealModeSafe = !WinVersion.empty() && WinVersion < VersionTuple(3, 10);
  StringRef Model = TC.getMemoryModel();
  bool FixedData =
      RealModeSafe && (IsDLL || Model == "compact" || Model == "large");
  std::string WinVersionText;
  if (!WinVersion.empty()) {
    unsigned Minor = WinVersion.getMinor().value_or(0);
    WinVersionText = (Twine(WinVersion.getMajor()) +
                      (Minor < 10 ? ".0" : ".") + Twine(Minor))
                         .str();
  }

  // lld (omf-ld) takes GNU-style options, and reads the Watcom directives
  // of the import lists and of -Wl,@file.
  if (watcom::useLLD(Args)) {
    if (Win16 || OS2) {
      CmdArgs.push_back(Win16 ? "--format=windows" : "--format=os2");
      if (IsDLL) {
        CmdArgs.push_back("--dll");
        // An OS/2 DLL is initialized for each process that loads it, and
        // each process gets its own DGROUP, so that the C library in the
        // DLL keeps a state for each.
        if (OS2)
          CmdArgs.append({"--init-instance", "--multiple-data"});
      } else if (OS2) {
        CmdArgs.push_back(Args.hasArg(options::OPT_mwindows)
                              ? "--app-type=pm"
                              : "--app-type=compatible");
      }
      CmdArgs.push_back("--heap=4096");
      if (!IsDLL)
        CmdArgs.push_back("--stack=8192");
      if (!WinVersionText.empty())
        CmdArgs.push_back(
            Args.MakeArgString("--windows-version=" + WinVersionText));
      if (RealModeSafe) {
        CmdArgs.push_back("--segment-flags=code:fixed");
        if (FixedData)
          CmdArgs.push_back("--segment-flags=data:fixed");
      } else {
        CmdArgs.push_back("--protmode");
      }
    }
    if (IsCOM)
      CmdArgs.push_back("--format=com");
    // Drop code that nothing references. With COMDATs this removes unused
    // functions, such as most of an explicitly instantiated libc++ template.
    CmdArgs.push_back("--gc-sections");
    CmdArgs.push_back("-o");
    CmdArgs.push_back(LinkOut);
    // Libraries that the driver did not find are searched for by omf-ld.
    for (const Arg *A : Args.filtered(options::OPT_L))
      CmdArgs.push_back(Args.MakeArgString("-L" + Twine(A->getValue())));
    for (const std::string &Dir : TC.getFilePaths())
      CmdArgs.push_back(Args.MakeArgString("-L" + Dir));
    bool HaveResources = false;
    for (const LinkInput &In : LinkInputs) {
      if (In.Kind == LinkInput::Resource) {
        if (HaveResources)
          TC.getDriver().Diag(diag::err_drv_msdos_one_res_file);
        HaveResources = true;
        CmdArgs.push_back(Args.MakeArgString(Twine("--resource=") + In.Value));
        continue;
      }
      bool NamedLibrary = In.Kind == LinkInput::Library &&
                          !llvm::sys::path::has_parent_path(In.Value) &&
                          !llvm::sys::fs::exists(In.Value);
      CmdArgs.push_back(
          NamedLibrary ? Args.MakeArgString("-l" + Twine(In.Value)) : In.Value);
    }
    addImportList();
    std::string Linker = watcom::getLLDPath(TC, Args);
    C.addCommand(std::make_unique<Command>(
        JA, *this, ResponseFileSupport::AtFileUTF8(),
        Args.MakeArgString(Linker), CmdArgs, Inputs, Output));
    if (CPM)
      addCMDFileJob(C, JA, *this, LinkOut, Output, Inputs, Args);
    return;
  }

  // The Watcom linkers (wlink and JWlink) take directives.
  CmdArgs.push_back("format");
  CmdArgs.push_back(Win16 ? "windows" : OS2 ? "os2" : "dos");
  if (IsCOM)
    CmdArgs.push_back("com");
  if (IsDLL) {
    CmdArgs.push_back("dll");
    // An OS/2 DLL is initialized for each process that loads it, and each
    // process gets its own DGROUP (below), so that the C library in the DLL
    // keeps a state for each.
    if (OS2)
      CmdArgs.push_back("initinstance");
  }
  // An OS/2 program runs in a window of the Presentation Manager, as
  // text-mode programs that keep to the VIO subset do (-mwindows for a PM
  // program).
  else if (OS2)
    CmdArgs.push_back(Args.hasArg(options::OPT_mwindows) ? "pm"
                                                         : "pmcompatible");
  CmdArgs.push_back("option");
  CmdArgs.push_back("quiet");
  // Drop code that nothing references. With COMDATs this removes unused
  // functions, such as most of an explicitly instantiated libc++ template.
  CmdArgs.push_back("option");
  CmdArgs.push_back("eliminate");
  // DOS ignores a stack segment in a .COM program; the startup code may still
  // define an empty one to mark the end of BSS.
  if (IsCOM) {
    CmdArgs.push_back("disable");
    CmdArgs.push_back("1087");
  }

  CmdArgs.push_back("name");
  CmdArgs.push_back(quoteName(Args, LinkOut));

  // With -g, the linker puts the DWARF sections of the objects in an ELF
  // image at the end of the program (or in the file that "option symfile"
  // names), and adds the publics of the modules without DWARF. The
  // directive applies to the files that follow it. A CP/M-86 CMD file has
  // no room for it.
  if (!CPM) {
    const Arg *G = Args.getLastArg(options::OPT_g_Group);
    if (G && !G->getOption().matches(options::OPT_g0))
      CmdArgs.append({"debug", "dwarf", "all"});
  }

  for (const Arg *A : Args.filtered(options::OPT_L)) {
    CmdArgs.push_back("libpath");
    CmdArgs.push_back(quoteName(Args, A->getValue()));
  }

  if (Win16) {
    CmdArgs.push_back("option");
    CmdArgs.push_back("heapsize=4096");
    if (!IsDLL) {
      CmdArgs.push_back("option");
      CmdArgs.push_back("stack=8192");
    }
    if (!WinVersionText.empty()) {
      CmdArgs.push_back("option");
      CmdArgs.push_back(Args.MakeArgString("version=" + WinVersionText));
    }
    if (RealModeSafe) {
      CmdArgs.append({"segment", "type", "code", "fixed"});
      // A DLL's code loads its data segment with "mov ax, DGROUP", which
      // Windows cannot update either, as old .DEF files had DATA FIXED.
      if (FixedData)
        CmdArgs.append({"segment", "type", "data", "fixed"});
    } else {
      CmdArgs.push_back("option");
      CmdArgs.push_back("protmode");
    }
  }

  // OS/2 1.x: the local heap and the stack are in DGROUP; a DLL runs on its
  // caller's stack. The program runs in protected mode only (it is not a
  // Family API program, which DOS can run too).
  if (OS2) {
    CmdArgs.push_back("option");
    CmdArgs.push_back("heapsize=4096");
    if (!IsDLL) {
      CmdArgs.push_back("option");
      CmdArgs.push_back("stack=8192");
    } else {
      CmdArgs.append({"option", "manyautodata"});
    }
    CmdArgs.append({"option", "protmode"});
  }

  bool HaveResources = false;
  for (const LinkInput &In : LinkInputs) {
    switch (In.Kind) {
    case LinkInput::Object:
      CmdArgs.push_back("file");
      CmdArgs.push_back(quoteName(Args, In.Value));
      break;
    // Watcom linkers take libraries only with the library directive.
    case LinkInput::Library:
      CmdArgs.push_back("library");
      CmdArgs.push_back(quoteName(Args, In.Value));
      break;
    case LinkInput::Resource:
      if (HaveResources)
        TC.getDriver().Diag(diag::err_drv_msdos_one_res_file);
      HaveResources = true;
      CmdArgs.push_back("option");
      CmdArgs.push_back(
          Args.MakeArgString(Twine("resource=") + quoteName(Args, In.Value)));
      break;
    // -Wl, and -Xlinker values are linker directives.
    case LinkInput::LinkerArg:
      CmdArgs.push_back(In.Value);
      break;
    }
  }

  addImportList();

  std::string Linker = watcom::getLinkerPath(TC, Args);
  C.addCommand(std::make_unique<Command>(JA, *this, ResponseFileSupport::None(),
                                         Args.MakeArgString(Linker), CmdArgs,
                                         Inputs, Output));
  if (CPM)
    addCMDFileJob(C, JA, *this, LinkOut, Output, Inputs, Args);
}
