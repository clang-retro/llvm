//===-- AlphaMCAsmInfo.cpp - Alpha asm properties ---------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "AlphaMCAsmInfo.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/TargetParser/Triple.h"

using namespace llvm;

/// Print an Alpha expression operator, such as %hi(sym).
void llvm::printAlphaSpecifierExpr(const MCAsmInfo &MAI, raw_ostream &OS,
                                   const MCSpecifierExpr &Expr) {
  switch (Expr.getSpecifier()) {
  case Alpha::S_HI:
    OS << "%hi(";
    break;
  case Alpha::S_LO:
    OS << "%lo(";
    break;
  default:
    MAI.printExpr(OS, *Expr.getSubExpr());
    return;
  }
  MAI.printExpr(OS, *Expr.getSubExpr());
  OS << ')';
}

/// Construct the COFF syntax of Windows NT, with 32-bit pointers.
AlphaCOFFMCAsmInfo::AlphaCOFFMCAsmInfo(const MCTargetOptions &Options)
    : AlphaMCAsmInfoMixin(4, Options) {}

/// Construct the ELF syntax, with 64-bit pointers.
AlphaELFMCAsmInfo::AlphaELFMCAsmInfo(const Triple &TT,
                                     const MCTargetOptions &Options)
    : AlphaMCAsmInfoMixin(8, TT, Options) {}
