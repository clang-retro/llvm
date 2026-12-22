//===--- SuperH.cpp - Implement SuperH target feature support -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the SuperH TargetInfo.
//
//===----------------------------------------------------------------------===//

#include "SuperH.h"
#include "clang/Basic/MacroBuilder.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/StringSwitch.h"

using namespace clang;
using namespace clang::targets;

namespace {
/// A CPU that the SuperH back end knows.
struct SHCPUInfo {
  llvm::StringLiteral Name;
  unsigned ISA;
  bool SH4A;
  bool SH2A;
  bool DSP;
  SuperHTargetInfo::FPUKind FPU;
};
} // namespace

using FK = SuperHTargetInfo::FPUKind;

/// The CPUs. The names agree with the processors in SuperH.td.
static constexpr SHCPUInfo CPUInfo[] = {
    {{"generic"}, 1, false, false, false, FK::None},
    {{"sh1"}, 1, false, false, false, FK::None},
    {{"sh2"}, 2, false, false, false, FK::None},
    {{"j2"}, 2, false, false, false, FK::None},
    {{"sh2e"}, 2, false, false, false, FK::Single},
    {{"sh2a"}, 2, false, true, false, FK::Double},
    {{"sh2a-nofpu"}, 2, false, true, false, FK::None},
    {{"sh3"}, 3, false, false, false, FK::None},
    {{"sh3e"}, 3, false, false, false, FK::Single},
    {{"sh4"}, 4, false, false, false, FK::Double},
    {{"sh4-nofpu"}, 4, false, false, false, FK::None},
    {{"sh4a"}, 4, true, false, false, FK::Double},
    {{"sh4a-nofpu"}, 4, true, false, false, FK::None},
    {{"sh7091"}, 4, false, false, false, FK::Double},
    {{"sh7750"}, 4, false, false, false, FK::Double},
    {{"sh7751"}, 4, false, false, false, FK::Double},
    {{"sh7780"}, 4, true, false, false, FK::Double},
    {{"sh-dsp"}, 2, false, false, true, FK::None},
    {{"sh3-dsp"}, 3, false, false, true, FK::None},
    {{"sh4al-dsp"}, 4, true, false, true, FK::None},
    // The SH-5 (SHcompact or SHmedia). Its SHcompact FPU is the SH-4 FPU.
    {{"sh5"}, 5, false, false, false, FK::Double},
    {{"sh5-nofpu"}, 5, false, false, false, FK::None},
};

/// Makes the target. The types agree with GCC: 64-bit integers and double
/// are aligned to 4 bytes, long double is a 64-bit double, wchar_t is long.
SuperHTargetInfo::SuperHTargetInfo(const llvm::Triple &Triple,
                                   const TargetOptions &)
    : TargetInfo(Triple) {
  BigEndian = Triple.getArch() == llvm::Triple::sheb;
  TLSSupported = false;
  LongLongAlign = 32;
  DoubleAlign = 32;
  LongDoubleWidth = 64;
  LongDoubleAlign = 32;
  LongDoubleFormat = &llvm::APFloat::IEEEdouble();
  SuitableAlign = 32;
  DefaultAlignForAttributeAligned = 32;
  // The SH-5 ABI (GCC sh64) aligns 64-bit integers and doubles to 8 bytes.
  if (Triple.getSubArch() == llvm::Triple::SuperHSubArch_5) {
    LongLongAlign = DoubleAlign = LongDoubleAlign = 64;
    SuitableAlign = DefaultAlignForAttributeAligned = 64;
  }
  MaxAtomicPromoteWidth = MaxAtomicInlineWidth = 32;
  SizeType = UnsignedInt;
  PtrDiffType = SignedInt;
  IntPtrType = SignedInt;
  WCharType = SignedLong;
  WIntType = UnsignedInt;
  Char32Type = UnsignedInt;
  SigAtomicType = SignedInt;
  // GCC sh-elf (bare metal, KallistiOS) puts "_" before the C names. The
  // data layout ("m:_") does the same for the symbols.
  if (Triple.isOSBinFormatELF() && Triple.getOS() == llvm::Triple::UnknownOS)
    UserLabelPrefix = "_";
  resetDataLayout();
}

/// Returns true if Name is in the CPU table.
bool SuperHTargetInfo::isValidCPUName(StringRef Name) const {
  return llvm::any_of(CPUInfo,
                      [&](const SHCPUInfo &Info) { return Info.Name == Name; });
}

/// Adds the CPU names to Values.
void SuperHTargetInfo::fillValidCPUList(
    SmallVectorImpl<StringRef> &Values) const {
  for (const SHCPUInfo &Info : CPUInfo)
    Values.push_back(Info.Name);
}

/// Sets the CPU. SH-2E and SH-3E have a single-precision FPU only, so
/// double is float on them, as in GCC.
bool SuperHTargetInfo::setCPU(StringRef Name) {
  const auto *It = llvm::find_if(
      CPUInfo, [&](const SHCPUInfo &Info) { return Info.Name == Name; });
  if (It == std::end(CPUInfo))
    return false;
  CPU = Name.str();
  ISA = It->ISA;
  IsSH4A = It->SH4A;
  IsSH2A = It->SH2A;
  HasDSP = It->DSP;
  FPU = It->FPU;
  SingleOnly = FPU == FK::Single;
  // The SH-5 ABI keeps FPSCR.PR at 0 at function boundaries, as
  // -m4-single does.
  SingleDefault = ISA == 5 && FPU == FK::Double;
  return true;
}

/// Reads the FPU mode features. "+fpu-single-only" makes double 32 bits.
/// "+fpu-single" keeps double 64 bits, but FPSCR.PR is 0 at calls.
bool SuperHTargetInfo::handleTargetFeatures(std::vector<std::string> &Features,
                                            DiagnosticsEngine &Diags) {
  for (const std::string &F : Features) {
    if (F == "+fpu-single-only" && FPU != FK::None)
      SingleOnly = true;
    else if (F == "+fpu-single" && FPU == FK::Double)
      SingleDefault = true;
    else if (F == "+shmedia" && ISA == 5)
      IsSHmedia = true;
  }
  if (SingleOnly) {
    DoubleWidth = 32;
    DoubleAlign = 32;
    DoubleFormat = &llvm::APFloat::IEEEsingle();
  }
  return true;
}

/// Returns true for "sh", the ISA levels of the CPU, "sh2a", "dsp" and
/// the FPU kinds.
bool SuperHTargetInfo::hasFeature(StringRef Feature) const {
  return llvm::StringSwitch<bool>(Feature)
      .Case("sh", true)
      .Case("sh2", ISA >= 2)
      .Case("sh3", ISA >= 3)
      .Case("sh4", ISA >= 4)
      .Case("sh5", ISA >= 5)
      .Case("shmedia", IsSHmedia)
      .Case("sh4a", IsSH4A)
      .Case("sh2a", IsSH2A)
      .Case("dsp", HasDSP)
      .Case("fpu", FPU != FK::None)
      .Case("fpu-double", FPU == FK::Double && !SingleOnly)
      .Case("fpu-single", SingleDefault)
      .Case("fpu-single-only", SingleOnly)
      .Default(false);
}

/// Returns the register names: r0-r15, fr0-fr15, the double and vector
/// registers and the system registers.
ArrayRef<const char *> SuperHTargetInfo::getGCCRegNames() const {
  static const char *const GCCRegNames[] = {
      "r0",   "r1",   "r2",   "r3",   "r4",   "r5",  "r6",   "r7",  "r8",
      "r9",   "r10",  "r11",  "r12",  "r13",  "r14", "r15",  "fr0", "fr1",
      "fr2",  "fr3",  "fr4",  "fr5",  "fr6",  "fr7", "fr8",  "fr9", "fr10",
      "fr11", "fr12", "fr13", "fr14", "fr15", "dr0", "dr2",  "dr4", "dr6",
      "dr8",  "dr10", "dr12", "dr14", "xd0",  "xd2", "xd4",  "xd6", "xd8",
      "xd10", "xd12", "xd14", "fv0",  "fv4",  "fv8", "fv12", "pr",  "t",
      "mach", "macl", "gbr",  "fpul", "fpscr"};
  return llvm::ArrayRef(GCCRegNames);
}

/// Returns the other register names: sp is r15 and fp is r14.
ArrayRef<TargetInfo::GCCRegAlias> SuperHTargetInfo::getGCCRegAliases() const {
  static const TargetInfo::GCCRegAlias Aliases[] = {
      {{"sp"}, "r15"},
      {{"fp"}, "r14"},
  };
  return llvm::ArrayRef(Aliases);
}

/// Accepts f, d and z. The other constraints are the generic ones.
bool SuperHTargetInfo::validateAsmConstraint(
    const char *&Name, TargetInfo::ConstraintInfo &Info) const {
  switch (*Name) {
  case 'f': // An FPU register fr0-fr15.
  case 'd': // A double register dr0-dr14.
  case 'z': // The register r0.
    Info.setAllowsRegister();
    return true;
  default:
    return false;
  }
}

/// Defines the macros that GCC defines for the same options.
void SuperHTargetInfo::getTargetDefines(const LangOptions &Opts,
                                        MacroBuilder &Builder) const {
  Builder.defineMacro("__sh__");
  Builder.defineMacro(BigEndian ? "__BIG_ENDIAN__" : "__LITTLE_ENDIAN__");
  // GCC defines the word order of floating-point values. C libraries (for
  // example newlib and picolibc) use it to find the layout of a double.
  Builder.defineMacro("__FLOAT_WORD_ORDER__", BigEndian
                                                  ? "__ORDER_BIG_ENDIAN__"
                                                  : "__ORDER_LITTLE_ENDIAN__");

  const bool HasFPU = FPU != FK::None;
  // The SH-4 macro of the FPU mode.
  auto SH4Mode = [&]() -> const char * {
    if (!HasFPU)
      return "__SH4_NOFPU__";
    if (SingleOnly)
      return "__SH4_SINGLE_ONLY__";
    return SingleDefault ? "__SH4_SINGLE__" : "__SH4__";
  };

  switch (ISA) {
  case 5:
    // The SH-5 with 32-bit pointers, in SHcompact or SHmedia mode. GCC
    // gives the modes without an FPU the SH-4 macro of an SH-4 without an
    // FPU, and SHmedia with an FPU __FMOVD_ENABLED__.
    Builder.defineMacro("__SH5__", "32");
    Builder.defineMacro("__SHMEDIA__", IsSHmedia ? "1" : "0");
    if (!HasFPU)
      Builder.defineMacro("__SH4_NOFPU__");
    else if (IsSHmedia)
      Builder.defineMacro("__FMOVD_ENABLED__");
    break;
  case 1:
    Builder.defineMacro("__sh1__");
    Builder.defineMacro("__SH1__");
    break;
  case 2:
    if (IsSH2A) {
      Builder.defineMacro("__SH2A__");
      if (FPU == FK::Double && !SingleOnly)
        Builder.defineMacro(SingleDefault ? "__SH2A_SINGLE__"
                                          : "__SH2A_DOUBLE__");
      else
        Builder.defineMacro(HasFPU ? "__SH2A_SINGLE_ONLY__" : "__SH2A_NOFPU__");
    } else if (HasFPU) {
      Builder.defineMacro("__SH2E__");
    } else {
      Builder.defineMacro("__sh2__");
      Builder.defineMacro("__SH2__");
    }
    break;
  case 3:
    if (HasFPU) {
      Builder.defineMacro("__SH3E__");
    } else {
      Builder.defineMacro("__sh3__");
      Builder.defineMacro("__SH3__");
    }
    break;
  default:
    if (IsSH4A) {
      Builder.defineMacro("__SH4A__");
      Builder.defineMacro(SH4Mode());
    } else if (!HasFPU) {
      // GCC treats -m4-nofpu as an SH-3.
      Builder.defineMacro("__sh3__");
      Builder.defineMacro("__SH3__");
      Builder.defineMacro("__SH4_NOFPU__");
    } else {
      Builder.defineMacro(SH4Mode());
    }
    break;
  }

  if (HasFPU)
    Builder.defineMacro("__SH_FPU_ANY__");
  if (FPU == FK::Double && !SingleOnly)
    Builder.defineMacro("__SH_FPU_DOUBLE__");
  Builder.defineMacro("__SH_ATOMIC_MODEL_NONE__");
}

/// Makes the target. The Microsoft compilers align 64-bit integers and
/// double to 8 bytes.
WinCESuperHTargetInfo::WinCESuperHTargetInfo(const llvm::Triple &Triple,
                                             const TargetOptions &Opts)
    : WindowsTargetInfo<SuperHTargetInfo>(Triple, Opts) {
  LongLongAlign = 64;
  DoubleAlign = 64;
  LongDoubleAlign = 64;
  SuitableAlign = 64;
  // Windows CE uses emulated TLS (__emutls_get_address).
  TLSSupported = true;
  TheCXXABI.set(TargetCXXABI::GenericItanium);
}

/// Defines the macros. The Windows CE build files of SuperH define SHx,
/// SH3 or SH4, and _SH3_ or _SH4_. _M_SH is the macro of the compiler.
void WinCESuperHTargetInfo::getTargetDefines(const LangOptions &Opts,
                                             MacroBuilder &Builder) const {
  WindowsTargetInfo<SuperHTargetInfo>::getTargetDefines(Opts, Builder);
  Builder.defineMacro("SHx");
  Builder.defineMacro("_SHX_");
  Builder.defineMacro("_M_SH");
  if (getISA() >= 4) {
    Builder.defineMacro("SH4");
    Builder.defineMacro("_SH4_");
  } else {
    Builder.defineMacro("SH3");
    Builder.defineMacro("_SH3_");
  }
}

/// Ignores __stdcall, __thiscall, __fastcall and __vectorcall.
TargetInfo::CallingConvCheckResult
WinCESuperHTargetInfo::checkCallingConvention(CallingConv CC) const {
  switch (CC) {
  case CC_X86StdCall:
  case CC_X86ThisCall:
  case CC_X86FastCall:
  case CC_X86VectorCall:
    return CCCR_Ignore;
  case CC_C:
    return CCCR_OK;
  default:
    return CCCR_Warning;
  }
}
