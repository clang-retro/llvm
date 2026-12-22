//===-- SuperHMCAsmInfo.cpp - SuperH assembly properties ------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SuperHMCAsmInfo.h"
#include "llvm/ADT/Enum.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCValue.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

constexpr EnumStringDef<MCAsmInfo::AtSpecifierKind> AtSpecifierDefs[] = {
    {{"GOT"}, SH::S_GOT},           {{"GOTOFF"}, SH::S_GOTOFF},
    {{"PLT"}, SH::S_PLT},           {{"GOTPC"}, SH::S_GOTPC},
    {{"TLSGD"}, SH::S_TLSGD},       {{"TLSLDM"}, SH::S_TLSLDM},
    {{"DTPOFF"}, SH::S_DTPOFF},     {{"GOTTPOFF"}, SH::S_GOTTPOFF},
    {{"TPOFF"}, SH::S_TPOFF},
};
constexpr auto AtSpecifiers = BUILD_ENUM_STRINGS(AtSpecifierDefs);

/// Print an SHmedia part of a value as GNU as writes it:
/// "(x >> 16) & 65535".
static void printSpecifierExpr(const MCAsmInfo &MAI, raw_ostream &OS,
                               const MCSpecifierExpr &E) {
  unsigned Shift = SH::getImm16Shift(E.getSpecifier());
  OS << '(';
  if (Shift)
    OS << '(';
  MAI.printExpr(OS, *E.getSubExpr());
  if (Shift)
    OS << " >> " << Shift << ')';
  OS << " & 65535)";
}

/// Evaluate an SHmedia part of a value. Unlike the default, the value can
/// be a difference ("(sym - .) & 65535"): the relocation is PC-relative.
static bool evaluateSpecifierExpr(const MCSpecifierExpr &E, MCValue &Res,
                                  const MCAssembler *Asm) {
  if (!E.getSubExpr()->evaluateAsRelocatable(Res, Asm))
    return false;
  Res.setSpecifier(E.getSpecifier());
  return true;
}

SuperHMCAsmInfo::SuperHMCAsmInfo(const Triple &TT,
                                 const MCTargetOptions &Options)
    : SuperHMCAsmInfoBase(TT, TT, Options) {
  UseAtForSpecifier = true;
  initializeAtSpecifiers(AtSpecifiers);
  SpecifierExprPrintFn = printSpecifierExpr;
  SpecifierExprEvaluateFn = evaluateSpecifierExpr;
}

SuperHCOFFMCAsmInfo::SuperHCOFFMCAsmInfo(const Triple &TT,
                                         const MCTargetOptions &Options)
    : SuperHMCAsmInfoBase(TT, Options) {
  // Local labels start with ".L", as on the other GNU COFF targets.
  InternalSymbolPrefix = ".L";
}
