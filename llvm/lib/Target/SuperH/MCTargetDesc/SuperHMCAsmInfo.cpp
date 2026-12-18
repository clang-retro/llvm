//===-- SuperHMCAsmInfo.cpp - SuperH assembly properties ------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SuperHMCAsmInfo.h"
#include "llvm/ADT/Enum.h"

using namespace llvm;

constexpr EnumStringDef<MCAsmInfo::AtSpecifierKind> AtSpecifierDefs[] = {
    {{"GOT"}, SH::S_GOT},           {{"GOTOFF"}, SH::S_GOTOFF},
    {{"PLT"}, SH::S_PLT},           {{"GOTPC"}, SH::S_GOTPC},
    {{"TLSGD"}, SH::S_TLSGD},       {{"TLSLDM"}, SH::S_TLSLDM},
    {{"DTPOFF"}, SH::S_DTPOFF},     {{"GOTTPOFF"}, SH::S_GOTTPOFF},
    {{"TPOFF"}, SH::S_TPOFF},
};
constexpr auto AtSpecifiers = BUILD_ENUM_STRINGS(AtSpecifierDefs);

SuperHMCAsmInfo::SuperHMCAsmInfo(const Triple &TT,
                                 const MCTargetOptions &Options)
    : SuperHMCAsmInfoBase(TT, TT, Options) {
  UseAtForSpecifier = true;
  initializeAtSpecifiers(AtSpecifiers);
}

SuperHCOFFMCAsmInfo::SuperHCOFFMCAsmInfo(const Triple &TT,
                                         const MCTargetOptions &Options)
    : SuperHMCAsmInfoBase(TT, Options) {
  // Local labels start with ".L", as on the other GNU COFF targets.
  InternalSymbolPrefix = ".L";
}
