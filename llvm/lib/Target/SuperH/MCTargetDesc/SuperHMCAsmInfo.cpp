//===-- SuperHMCAsmInfo.cpp - SuperH assembly properties ------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SuperHMCAsmInfo.h"
#include "llvm/ADT/Enum.h"
#include "llvm/TargetParser/Triple.h"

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
    : MCAsmInfoELF(TT, Options) {
  IsLittleEndian = TT.isLittleEndian();
  CodePointerSize = 4;
  CalleeSaveStackSlotSize = 4;
  // GNU as uses "!" for comments on SuperH. "#" starts an immediate.
  CommentString = "!";
  // ".align N" aligns to 2**N bytes, as in GNU as.
  AlignmentIsInBytes = false;
  // ".word" is 16 bits on SuperH.
  Data16bitsDirective = "\t.word\t";
  Data32bitsDirective = "\t.long\t";
  Data64bitsDirective = nullptr;
  MinInstAlignment = 2;
  MaxInstLength = 2;
  SupportsDebugInformation = true;
  UseAtForSpecifier = true;
  initializeAtSpecifiers(AtSpecifiers);
}
