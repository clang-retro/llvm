//===--- SuperH.cpp - SuperH Helpers for Tools ------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SuperH.h"
#include "clang/Driver/Driver.h"
#include "clang/Options/Options.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Option/ArgList.h"

using namespace clang::driver;
using namespace clang::driver::tools;
using namespace clang;
using namespace llvm::opt;

/// Returns the last GCC CPU option (-m1 to -m4a-single-only), or null.
static const Arg *getCPUOption(const ArgList &Args) {
  return Args.getLastArg(options::OPT_m1, options::OPT_m2, options::OPT_m2e,
                         options::OPT_m2a, options::OPT_m2a_nofpu,
                         options::OPT_m2a_single,
                         options::OPT_m2a_single_only, options::OPT_m3, options::OPT_m3e, options::OPT_m4,
                         options::OPT_m4_nofpu, options::OPT_m4_single,
                         options::OPT_m4_single_only, options::OPT_m4a,
                         options::OPT_m4a_nofpu, options::OPT_m4a_single,
                         options::OPT_m4a_single_only);
}

/// Returns the CPU of the triple. The names without an ISA number ("sh",
/// "shel", "sheb") give "generic" (SH-1), as in the back end.
static std::string getTripleCPU(const llvm::Triple &Triple) {
  StringRef Arch = Triple.getArchName();
  if (Arch.size() < 3 || !llvm::isDigit(Arch[2]))
    return "generic";
  switch (Triple.getSubArch()) {
  case llvm::Triple::SuperHSubArch_1:
    return "sh1";
  case llvm::Triple::SuperHSubArch_2:
    return "sh2";
  case llvm::Triple::SuperHSubArch_2a:
    return "sh2a";
  case llvm::Triple::SuperHSubArch_2e:
    return "sh2e";
  case llvm::Triple::SuperHSubArch_3:
    return "sh3";
  case llvm::Triple::SuperHSubArch_3e:
    return "sh3e";
  case llvm::Triple::SuperHSubArch_4:
    return "sh4";
  case llvm::Triple::SuperHSubArch_4a:
    return "sh4a";
  default:
    return "generic";
  }
}

/// Returns the CPU of the GCC option, -mcpu= or the triple.
std::string superh::getSuperHTargetCPU(const ArgList &Args,
                                       const llvm::Triple &Triple) {
  if (const Arg *A = getCPUOption(Args)) {
    switch (A->getOption().getID()) {
    case options::OPT_m1:
      return "sh1";
    case options::OPT_m2:
      return "sh2";
    case options::OPT_m2e:
      return "sh2e";
    case options::OPT_m2a:
    case options::OPT_m2a_single:
    case options::OPT_m2a_single_only:
      return "sh2a";
    case options::OPT_m2a_nofpu:
      return "sh2a-nofpu";
    case options::OPT_m3:
      return "sh3";
    case options::OPT_m3e:
      return "sh3e";
    case options::OPT_m4_nofpu:
      return "sh4-nofpu";
    case options::OPT_m4a:
    case options::OPT_m4a_single:
    case options::OPT_m4a_single_only:
      return "sh4a";
    case options::OPT_m4a_nofpu:
      return "sh4a-nofpu";
    default:
      return "sh4";
    }
  }
  if (const Arg *A = Args.getLastArg(options::OPT_mcpu_EQ))
    return A->getValue();
  std::string CPU = getTripleCPU(Triple);
  // Windows CE runs on SH-3 and SH-4 only.
  if (Triple.isOSWinCE() && CPU != "sh4" && CPU != "sh4a")
    return "sh3";
  return CPU;
}

/// Adds the features of the FPU mode, fsca and fsrra.
void superh::getSuperHTargetFeatures(const Driver &D,
                                     const llvm::Triple &Triple,
                                     const ArgList &Args,
                                     std::vector<StringRef> &Features) {
  if (const Arg *A = getCPUOption(Args)) {
    switch (A->getOption().getID()) {
    case options::OPT_m2a_single:
    case options::OPT_m4_single:
    case options::OPT_m4a_single:
      Features.push_back("+fpu-single");
      break;
    case options::OPT_m2a_single_only:
    case options::OPT_m4_single_only:
    case options::OPT_m4a_single_only:
      Features.push_back("+fpu-single-only");
      break;
    default:
      break;
    }
  } else if (Triple.isOSWinCE()) {
    // Windows CE keeps FPSCR.PR at 0 (single precision) at calls.
    Features.push_back("+fpu-single");
  }
  if (const Arg *A = Args.getLastArg(options::OPT_mfsca, options::OPT_mno_fsca))
    Features.push_back(A->getOption().matches(options::OPT_mfsca) ? "+fsca"
                                                                  : "-fsca");
  if (const Arg *A =
          Args.getLastArg(options::OPT_mfsrra, options::OPT_mno_fsrra))
    Features.push_back(A->getOption().matches(options::OPT_mfsrra) ? "+fsrra"
                                                                   : "-fsrra");
}
