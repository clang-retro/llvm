//===--- SuperH.h - Declare SuperH target feature support -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file declares the SuperH TargetInfo. The types, the predefined macros
// and va_list agree with GCC for SH-1 to SH-4A (the GCC options -m1 to
// -m4a, -m4-single, -m4-single-only and -m4-nofpu).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_BASIC_TARGETS_SUPERH_H
#define LLVM_CLANG_LIB_BASIC_TARGETS_SUPERH_H

#include "OSTargets.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Basic/TargetOptions.h"
#include "llvm/Support/Compiler.h"
#include "llvm/TargetParser/Triple.h"

namespace clang {
namespace targets {

/// The SuperH target. The CPU gives the instruction set and the FPU. The
/// features "fpu-single" and "fpu-single-only" give the FPU mode of the
/// GCC options -m4-single and -m4-single-only.
class LLVM_LIBRARY_VISIBILITY SuperHTargetInfo : public TargetInfo {
public:
  /// The FPU of a CPU.
  enum class FPUKind { None, Single, Double };

  /// Makes the target with the GCC types. The CPU is set later.
  SuperHTargetInfo(const llvm::Triple &Triple, const TargetOptions &);

  /// Defines the GCC macros of the CPU and the FPU mode.
  void getTargetDefines(const LangOptions &Opts,
                        MacroBuilder &Builder) const override;

  /// Returns no target builtins.
  llvm::SmallVector<Builtin::InfosShard> getTargetBuiltins() const override {
    return {};
  }

  /// Returns the va_list kind: the GCC structure if the CPU has an FPU,
  /// else void *. On the SH-5, va_list is void * (a pointer to 8-byte
  /// slots).
  BuiltinVaListKind getBuiltinVaListKind() const override {
    return FPU != FPUKind::None && ISA != 5 ? TargetInfo::SuperHBuiltinVaList
                                            : TargetInfo::VoidPtrBuiltinVaList;
  }

  /// Returns the default clobbers of inline asm.
  std::string_view getClobbers() const override { return ""; }

  /// Returns the register names that inline asm can use.
  ArrayRef<const char *> getGCCRegNames() const override;

  /// Returns the other names of the registers.
  ArrayRef<TargetInfo::GCCRegAlias> getGCCRegAliases() const override;

  /// Accepts the SuperH constraints: f (FPU register), d (double register)
  /// and z (r0).
  bool validateAsmConstraint(const char *&Name,
                             TargetInfo::ConstraintInfo &Info) const override;

  /// Returns true if Name is a CPU that this target knows.
  bool isValidCPUName(StringRef Name) const override;

  /// Adds the CPU names to Values.
  void fillValidCPUList(SmallVectorImpl<StringRef> &Values) const override;

  /// Sets the CPU and its FPU.
  bool setCPU(StringRef Name) override;

  /// Reads "+fpu-single" and "+fpu-single-only", and sets the double type.
  bool handleTargetFeatures(std::vector<std::string> &Features,
                            DiagnosticsEngine &Diags) override;

  /// Returns true for the features of this target that are on.
  bool hasFeature(StringRef Feature) const override;

  /// GCC aligns long long and double to 4 bytes, also for variables.
  bool allowsLargerPreferedTypeAlignment() const override { return false; }

  /// Returns the ABI name.
  StringRef getABI() const override { return "gcc"; }

  /// The back end expands integer types of all sizes, so _BitInt is
  /// supported (libc++ uses it).
  bool hasBitIntType() const override { return true; }

  /// Returns the DWARF number of the register that holds EH data RegNo for
  /// a landing pad: r4 for the exception pointer and r5 for the selector,
  /// as in the back end.
  int getEHDataRegisterNumber(unsigned RegNo) const override {
    if (RegNo == 0)
      return 4;
    if (RegNo == 1)
      return 5;
    return -1;
  }

  /// Returns the size of a cache line: 32 bytes.
  std::pair<unsigned, unsigned> hardwareInterferenceSizes() const override {
    return std::make_pair(32, 32);
  }

  /// Returns true if double is 32 bits (SH-2E, SH-3E, -m4-single-only).
  bool isSingleOnly() const { return SingleOnly; }

protected:
  /// Returns the ISA level: 1, 2, 3, 4 or 5 (SH-5, SHcompact or SHmedia).
  unsigned getISA() const { return ISA; }

  /// Returns the FPU of the CPU.
  FPUKind getFPU() const { return FPU; }

private:
  std::string CPU;
  unsigned ISA = 1; ///< 1, 2, 3, 4 or 5.
  bool IsSH4A = false;
  bool IsSH2A = false;
  /// The CPU has the SH-DSP unit.
  bool HasDSP = false;
  FPUKind FPU = FPUKind::None;
  bool SingleDefault = false; ///< -m4-single: FPSCR.PR is 0 at calls.
  bool SingleOnly = false;    ///< double is float.
  bool IsSHmedia = false;     ///< SH-5 SHmedia mode (-m5-32media).
};

/// Windows CE on SuperH (SH-3 and SH-4), with the MinGW environment. The
/// types and the structure layout are those of the Microsoft compilers:
/// 64-bit integers and double are aligned to 8 bytes, and va_list is a
/// pointer to the next 4-byte argument slot.
class LLVM_LIBRARY_VISIBILITY WinCESuperHTargetInfo
    : public WindowsTargetInfo<SuperHTargetInfo> {
public:
  /// Makes the target with the Microsoft types.
  WinCESuperHTargetInfo(const llvm::Triple &Triple, const TargetOptions &Opts);

  /// Defines the GCC macros, the MinGW macros and the macros of the
  /// Windows CE compilers for SuperH.
  void getTargetDefines(const LangOptions &Opts,
                        MacroBuilder &Builder) const override;

  /// Returns the va_list kind: char *.
  BuiltinVaListKind getBuiltinVaListKind() const override {
    return TargetInfo::CharPtrBuiltinVaList;
  }

  /// Ignores the x86 calling conventions, as the other Windows RISC targets
  /// do.
  CallingConvCheckResult checkCallingConvention(CallingConv CC) const override;

  /// Returns the ABI name.
  StringRef getABI() const override { return "wince"; }
};

} // namespace targets
} // namespace clang

#endif // LLVM_CLANG_LIB_BASIC_TARGETS_SUPERH_H
