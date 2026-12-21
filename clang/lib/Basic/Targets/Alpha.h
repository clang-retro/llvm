//===--- Alpha.h - Declare DEC Alpha target feature support -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file declares the DEC Alpha TargetInfo objects. The main target is
// Windows NT 3.1 to 4.0 on Alpha: 64-bit registers, 32-bit pointers and
// 32-bit long. Other operating systems get the LP64 types of GCC.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_BASIC_TARGETS_ALPHA_H
#define LLVM_CLANG_LIB_BASIC_TARGETS_ALPHA_H

#include "OSTargets.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Basic/TargetOptions.h"
#include "llvm/Support/Compiler.h"
#include "llvm/TargetParser/Triple.h"

namespace clang {
namespace targets {

/// The DEC Alpha target. The CPU gives the instruction set extensions: BWX
/// (byte and word memory access), FIX (square root and moves between the
/// register files), CIX (bit counts) and MAX (multimedia).
class LLVM_LIBRARY_VISIBILITY AlphaTargetInfo : public TargetInfo {
public:
  /// Makes the target with the LP64 types of GCC.
  AlphaTargetInfo(const llvm::Triple &Triple, const TargetOptions &);

  /// Defines __alpha__, __alpha and the macros of the CPU.
  void getTargetDefines(const LangOptions &Opts,
                        MacroBuilder &Builder) const override;

  /// Returns no target builtins.
  llvm::SmallVector<Builtin::InfosShard> getTargetBuiltins() const override {
    return {};
  }

  /// Returns the va_list kind: a structure with the base address of the
  /// argument area and the offset of the next argument.
  BuiltinVaListKind getBuiltinVaListKind() const override {
    return TargetInfo::AlphaBuiltinVaList;
  }

  /// Returns the default clobbers of inline asm.
  std::string_view getClobbers() const override { return ""; }

  /// Returns the register names that inline asm can use.
  ArrayRef<const char *> getGCCRegNames() const override;

  /// Returns the software names of the registers.
  ArrayRef<TargetInfo::GCCRegAlias> getGCCRegAliases() const override;

  /// Accepts the Alpha constraint f (floating-point register).
  bool validateAsmConstraint(const char *&Name,
                             TargetInfo::ConstraintInfo &Info) const override;

  /// Returns true if Name is a CPU that this target knows.
  bool isValidCPUName(StringRef Name) const override;

  /// Adds the CPU names to Values.
  void fillValidCPUList(SmallVectorImpl<StringRef> &Values) const override;

  /// Sets the CPU.
  bool setCPU(StringRef Name) override;

  /// Returns true for "alpha" and for the extensions of the CPU.
  bool hasFeature(StringRef Feature) const override;

  /// Returns false: the target has no 128-bit integer type.
  bool hasInt128Type() const override { return false; }

  /// Returns true: _BitInt is supported.
  bool hasBitIntType() const override { return true; }

  /// Returns the DWARF number of the register that holds EH data RegNo for
  /// a landing pad: a0 (16) for the exception pointer and a1 (17) for the
  /// selector, as in the back end and in GCC.
  int getEHDataRegisterNumber(unsigned RegNo) const override {
    if (RegNo < 2)
      return 16 + RegNo;
    return -1;
  }

private:
  /// The extensions of a CPU.
  struct CPUInfo {
    StringRef Name;
    bool BWX, FIX, CIX, MAX;
  };

  /// Returns the extensions of a CPU, or null if Name is not known.
  static const CPUInfo *findCPU(StringRef Name);

  /// The selected CPU.
  const CPUInfo *CPU;
};

/// Windows NT on DEC Alpha. Pointers and long have 32 bits. A pointer in a
/// register is a sign-extended 32-bit value. long double is the same as
/// double.
class LLVM_LIBRARY_VISIBILITY WindowsAlphaTargetInfo
    : public WindowsTargetInfo<AlphaTargetInfo> {
public:
  /// Sets the Windows types.
  WindowsAlphaTargetInfo(const llvm::Triple &Triple, const TargetOptions &Opts);

  /// Accepts the x86 calling convention keywords of the Windows headers and
  /// ignores them, because Alpha has one calling convention.
  CallingConvCheckResult checkCallingConvention(CallingConv CC) const override;
};

/// Windows NT on Alpha with the Microsoft C++ ABI (the -msvc environment).
class LLVM_LIBRARY_VISIBILITY MicrosoftAlphaTargetInfo
    : public WindowsAlphaTargetInfo {
public:
  /// Selects the Microsoft C++ ABI.
  MicrosoftAlphaTargetInfo(const llvm::Triple &Triple,
                           const TargetOptions &Opts);

  /// Adds the macro of the Microsoft compiler for Alpha (_M_ALPHA).
  void getTargetDefines(const LangOptions &Opts,
                        MacroBuilder &Builder) const override;
};

/// Windows NT on Alpha with the Itanium C++ ABI (the -gnu environment, for
/// MinGW-w64 headers and libraries).
class LLVM_LIBRARY_VISIBILITY MinGWAlphaTargetInfo
    : public WindowsAlphaTargetInfo {
public:
  /// Selects the Itanium C++ ABI.
  MinGWAlphaTargetInfo(const llvm::Triple &Triple, const TargetOptions &Opts);

  /// Adds the macro that the Windows headers use for Alpha (_ALPHA_).
  void getTargetDefines(const LangOptions &Opts,
                        MacroBuilder &Builder) const override;
};

} // namespace targets
} // namespace clang
#endif // LLVM_CLANG_LIB_BASIC_TARGETS_ALPHA_H
