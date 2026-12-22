//===--- Alpha.cpp - Implement DEC Alpha target feature support -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the DEC Alpha TargetInfo objects.
//
//===----------------------------------------------------------------------===//

#include "Alpha.h"
#include "Targets.h"
#include "clang/Basic/MacroBuilder.h"
#include "llvm/ADT/StringSwitch.h"

using namespace clang;
using namespace clang::targets;

AlphaTargetInfo::AlphaTargetInfo(const llvm::Triple &Triple,
                                 const TargetOptions &)
    : TargetInfo(Triple), CPU(findCPU("generic")) {
  // GCC on Alpha Linux and Tru64 is LP64.
  LongWidth = LongAlign = PointerWidth = PointerAlign = 64;
  IntMaxType = SignedLong;
  Int64Type = SignedLong;
  SizeType = UnsignedLong;
  PtrDiffType = SignedLong;
  IntPtrType = SignedLong;
  SuitableAlign = 128;
  // LDL_L/STL_C and LDQ_L/STQ_C give lock-free operations up to 64 bits.
  MaxAtomicPromoteWidth = MaxAtomicInlineWidth = 64;
  resetDataLayout();
}

/// Returns the extensions of a CPU. The list agrees with the CPUs of the
/// back end (llvm/lib/Target/Alpha/Alpha.td).
const AlphaTargetInfo::CPUInfo *AlphaTargetInfo::findCPU(StringRef Name) {
  static const CPUInfo CPUs[] = {
      {"generic", false, false, false, false},
      {"ev4", false, false, false, false},
      {"ev45", false, false, false, false},
      {"ev5", false, false, false, false},
      {"ev56", true, false, false, false},
      {"pca56", true, false, false, true},
      {"ev6", true, true, false, true},
      {"ev67", true, true, true, true},
  };
  for (const CPUInfo &C : CPUs)
    if (C.Name == Name)
      return &C;
  return nullptr;
}

bool AlphaTargetInfo::isValidCPUName(StringRef Name) const {
  return findCPU(Name) != nullptr;
}

void AlphaTargetInfo::fillValidCPUList(
    SmallVectorImpl<StringRef> &Values) const {
  Values.append({"generic", "ev4", "ev45", "ev5", "ev56", "pca56", "ev6",
                 "ev67"});
}

bool AlphaTargetInfo::setCPU(StringRef Name) {
  const CPUInfo *C = findCPU(Name);
  if (!C)
    return false;
  CPU = C;
  return true;
}

bool AlphaTargetInfo::hasFeature(StringRef Feature) const {
  return llvm::StringSwitch<bool>(Feature)
      .Case("alpha", true)
      .Case("bwx", CPU->BWX)
      .Case("fix", CPU->FIX)
      .Case("cix", CPU->CIX)
      .Case("max", CPU->MAX)
      .Default(false);
}

/// Defines the GCC macros: __alpha__, __alpha, the CPU family
/// (__alpha_ev4__, __alpha_ev5__ or __alpha_ev6__) and one macro for each
/// extension. As GCC does, it does not define "alpha" in the GNU modes: that
/// name is a member of std::ctype_base.
void AlphaTargetInfo::getTargetDefines(const LangOptions &Opts,
                                       MacroBuilder &Builder) const {
  Builder.defineMacro("__alpha__");
  Builder.defineMacro("__alpha");
  Builder.defineMacro("__REGISTER_PREFIX__", "");
  StringRef Family = llvm::StringSwitch<StringRef>(CPU->Name)
                         .Cases({"ev56", "pca56", "ev5"}, "__alpha_ev5__")
                         .Cases({"ev6", "ev67"}, "__alpha_ev6__")
                         .Default("__alpha_ev4__");
  Builder.defineMacro(Family);
  if (CPU->BWX)
    Builder.defineMacro("__alpha_bwx__");
  if (CPU->FIX)
    Builder.defineMacro("__alpha_fix__");
  if (CPU->CIX)
    Builder.defineMacro("__alpha_cix__");
  if (CPU->MAX)
    Builder.defineMacro("__alpha_max__");
}

/// The register names of GCC: $0 to $31 and $f0 to $f31.
ArrayRef<const char *> AlphaTargetInfo::getGCCRegNames() const {
  static const char *const Names[] = {
      "$0",   "$1",   "$2",   "$3",   "$4",   "$5",   "$6",   "$7",
      "$8",   "$9",   "$10",  "$11",  "$12",  "$13",  "$14",  "$15",
      "$16",  "$17",  "$18",  "$19",  "$20",  "$21",  "$22",  "$23",
      "$24",  "$25",  "$26",  "$27",  "$28",  "$29",  "$30",  "$31",
      "$f0",  "$f1",  "$f2",  "$f3",  "$f4",  "$f5",  "$f6",  "$f7",
      "$f8",  "$f9",  "$f10", "$f11", "$f12", "$f13", "$f14", "$f15",
      "$f16", "$f17", "$f18", "$f19", "$f20", "$f21", "$f22", "$f23",
      "$f24", "$f25", "$f26", "$f27", "$f28", "$f29", "$f30", "$f31"};
  return llvm::ArrayRef(Names);
}

/// The software names of the integer registers.
ArrayRef<TargetInfo::GCCRegAlias> AlphaTargetInfo::getGCCRegAliases() const {
  static const TargetInfo::GCCRegAlias Aliases[] = {
      {{"v0"}, "$0"},          {{"t0"}, "$1"},   {{"t1"}, "$2"},
      {{"t2"}, "$3"},          {{"t3"}, "$4"},   {{"t4"}, "$5"},
      {{"t5"}, "$6"},          {{"t6"}, "$7"},   {{"t7"}, "$8"},
      {{"s0"}, "$9"},          {{"s1"}, "$10"},  {{"s2"}, "$11"},
      {{"s3"}, "$12"},         {{"s4"}, "$13"},  {{"s5"}, "$14"},
      {{"fp", "s6"}, "$15"},   {{"a0"}, "$16"},  {{"a1"}, "$17"},
      {{"a2"}, "$18"},         {{"a3"}, "$19"},  {{"a4"}, "$20"},
      {{"a5"}, "$21"},         {{"t8"}, "$22"},  {{"t9"}, "$23"},
      {{"t10"}, "$24"},        {{"t11"}, "$25"}, {{"ra"}, "$26"},
      {{"t12", "pv"}, "$27"},  {{"at"}, "$28"},  {{"gp"}, "$29"},
      {{"sp"}, "$30"},         {{"zero"}, "$31"},
  };
  return llvm::ArrayRef(Aliases);
}

bool AlphaTargetInfo::validateAsmConstraint(
    const char *&Name, TargetInfo::ConstraintInfo &Info) const {
  switch (*Name) {
  case 'f':
    Info.setAllowsRegister();
    return true;
  default:
    return false;
  }
}

WindowsAlphaTargetInfo::WindowsAlphaTargetInfo(const llvm::Triple &Triple,
                                               const TargetOptions &Opts)
    : WindowsTargetInfo<AlphaTargetInfo>(Triple, Opts) {
  LongWidth = LongAlign = PointerWidth = PointerAlign = 32;
  IntMaxType = SignedLongLong;
  Int64Type = SignedLongLong;
  SizeType = UnsignedInt;
  PtrDiffType = SignedInt;
  IntPtrType = SignedInt;
  LongDoubleWidth = LongDoubleAlign = 64;
  LongDoubleFormat = &llvm::APFloat::IEEEdouble();
  resetDataLayout();
}

TargetInfo::CallingConvCheckResult
WindowsAlphaTargetInfo::checkCallingConvention(CallingConv CC) const {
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

MicrosoftAlphaTargetInfo::MicrosoftAlphaTargetInfo(const llvm::Triple &Triple,
                                                   const TargetOptions &Opts)
    : WindowsAlphaTargetInfo(Triple, Opts) {
  TheCXXABI.set(TargetCXXABI::Microsoft);
}

void MicrosoftAlphaTargetInfo::getTargetDefines(const LangOptions &Opts,
                                                MacroBuilder &Builder) const {
  WindowsAlphaTargetInfo::getTargetDefines(Opts, Builder);
  Builder.defineMacro("_M_ALPHA", "1");
}

MinGWAlphaTargetInfo::MinGWAlphaTargetInfo(const llvm::Triple &Triple,
                                           const TargetOptions &Opts)
    : WindowsAlphaTargetInfo(Triple, Opts) {
  TheCXXABI.set(TargetCXXABI::GenericItanium);
}

void MinGWAlphaTargetInfo::getTargetDefines(const LangOptions &Opts,
                                            MacroBuilder &Builder) const {
  WindowsAlphaTargetInfo::getTargetDefines(Opts, Builder);
  Builder.defineMacro("_ALPHA_");
}
