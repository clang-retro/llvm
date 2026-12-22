//===-- SuperHInstrInfoSHmedia.cpp - SHmedia instruction information ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the instruction sequences of the SH-5 in SHmedia mode that
// the code generator makes after instruction selection: copies, constants
// and frame addresses.
//
//===----------------------------------------------------------------------===//

#include "SuperHInstrInfo.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;

/// Copy SrcReg to DestReg with "add src,r63,dst", as GCC does. Return false
/// if one of the registers is not an SHmedia general register.
bool SuperHInstrInfo::copySMRegister(MachineBasicBlock &MBB,
                                     MachineBasicBlock::iterator MI,
                                     const DebugLoc &DL, Register DestReg,
                                     Register SrcReg, bool KillSrc) const {
  if (!SH::SMGPRRegClass.contains(DestReg) ||
      !SH::SMGPRRegClass.contains(SrcReg))
    return false;
  BuildMI(MBB, MI, DL, get(SH::SM_ADD), DestReg)
      .addReg(SrcReg, getKillRegState(KillSrc))
      .addReg(SH::R63);
  return true;
}

/// Put the constant Imm in Reg. movi gives a sign-extended 16-bit value;
/// each shori shifts the register left by 16 and puts 16 bits in the low
/// part. A value of N * 16 bits (signed) takes N instructions.
///
/// \param Reg  The destination register (64 bits).
/// \param Imm  The value, as a 64-bit integer. An i32 value must be
///             sign-extended, as the register holds it.
void SuperHInstrInfo::loadSMImmediate(MachineBasicBlock &MBB,
                                      MachineBasicBlock::iterator MI,
                                      const DebugLoc &DL, Register Reg,
                                      int64_t Imm,
                                      MachineInstr::MIFlag Flag) const {
  unsigned Parts = 1;
  while (Parts < 4 && !isIntN(16 * Parts, Imm))
    ++Parts;
  // The first part is the high 16 bits, signed.
  BuildMI(MBB, MI, DL, get(SH::SM_MOVI), Reg)
      .addImm(SignExtend64<16>(Imm >> (16 * (Parts - 1))))
      .setMIFlag(Flag);
  for (int Part = Parts - 2; Part >= 0; --Part)
    BuildMI(MBB, MI, DL, get(SH::SM_SHORI), Reg)
        .addImm((Imm >> (16 * Part)) & 0xffff)
        .addReg(Reg)
        .setMIFlag(Flag);
}

/// Set Dst to Base + Offset: "addi.l base,offset,dst" if the offset has 10
/// bits, else the offset in Dst and "add.l dst,base,dst". Addresses are 32
/// bits, sign-extended.
void SuperHInstrInfo::addSMFrameOffset(MachineBasicBlock &MBB,
                                       MachineBasicBlock::iterator MI,
                                       const DebugLoc &DL, Register Dst,
                                       Register Base, int64_t Offset) const {
  if (isInt<10>(Offset)) {
    BuildMI(MBB, MI, DL, get(SH::SM_ADDI_L), Dst).addReg(Base).addImm(Offset);
    return;
  }
  loadSMImmediate(MBB, MI, DL, Dst, SignExtend64<32>(Offset));
  BuildMI(MBB, MI, DL, get(SH::SM_ADD_L), Dst).addReg(Dst).addReg(Base);
}
