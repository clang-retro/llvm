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

#include "MCTargetDesc/SuperHBaseInfo.h"
#include "SuperHInstrInfo.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;

/// Copy SrcReg to DestReg in SHmedia mode. A general register copy is
/// "add src,r63,dst", as GCC does. The floating-point copies are fmov.s and
/// fmov.d. The copies between the two register files are fmov.ls, fmov.sl,
/// fmov.qd and fmov.dq. Return false if no instruction copies the pair.
bool SuperHInstrInfo::copySMRegister(MachineBasicBlock &MBB,
                                     MachineBasicBlock::iterator MI,
                                     const DebugLoc &DL, Register DestReg,
                                     Register SrcReg, bool KillSrc) const {
  // The register files: general, single, double.
  enum { None, GPR, FPR, DPR };
  auto FileOf = [](Register R) {
    return SH::SMGPRRegClass.contains(R)   ? GPR
           : SH::SMFPRRegClass.contains(R) ? FPR
           : SH::SMDPRRegClass.contains(R) ? DPR
                                           : None;
  };
  const unsigned Dst = FileOf(DestReg), Src = FileOf(SrcReg);
  if (Dst == GPR && Src == GPR) {
    BuildMI(MBB, MI, DL, get(SH::SM_ADD), DestReg)
        .addReg(SrcReg, getKillRegState(KillSrc))
        .addReg(SH::R63);
    return true;
  }
  unsigned Opc = 0;
  if (Dst == FPR)
    Opc = Src == FPR ? SH::SM_FMOV_S : Src == GPR ? SH::SM_FMOV_LS : 0;
  else if (Dst == DPR)
    Opc = Src == DPR ? SH::SM_FMOV_D : Src == GPR ? SH::SM_FMOV_QD : 0;
  else if (Dst == GPR)
    Opc = Src == FPR ? SH::SM_FMOV_SL : Src == DPR ? SH::SM_FMOV_DQ : 0;
  if (!Opc)
    return false;
  BuildMI(MBB, MI, DL, get(Opc), DestReg)
      .addReg(SrcReg, getKillRegState(KillSrc));
  return true;
}

/// Return the opcode of the SHmedia branch with condition CC
/// (SHmedia::CondCode) that branches through a target register. With Imm, the
/// second operand is an immediate (beqi, bnei).
unsigned SuperHInstrInfo::getSMBranchOpcode(int64_t CC, bool Imm) {
  using namespace SHmedia;
  if (Imm)
    return CC == CondEQ ? SH::SM_BEQI : SH::SM_BNEI;
  switch (CC) {
  case CondEQ:
    return SH::SM_BEQ;
  case CondNE:
    return SH::SM_BNE;
  case CondGT:
    return SH::SM_BGT;
  case CondGE:
    return SH::SM_BGE;
  case CondGTU:
    return SH::SM_BGTU;
  case CondGEU:
    return SH::SM_BGEU;
  default:
    llvm_unreachable("unexpected SHmedia condition");
  }
}

/// Return the SHmedia register class of the physical register Reg: SMGPR,
/// SMFPR or SMDPR.
const TargetRegisterClass *SuperHInstrInfo::getSMRegClass(MCRegister Reg) {
  if (SH::SMDPRRegClass.contains(Reg))
    return &SH::SMDPRRegClass;
  if (SH::SMFPRRegClass.contains(Reg))
    return &SH::SMFPRRegClass;
  assert(SH::SMGPRRegClass.contains(Reg) && "not an SHmedia register");
  return &SH::SMGPRRegClass;
}

/// Return the store and the load opcodes that spill a register of RC in
/// SHmedia mode: st.q and ld.q (8 bytes, for an i32 or an i64 value),
/// fst.s and fld.s, or fst.d and fld.d.
std::pair<unsigned, unsigned>
SuperHInstrInfo::getSMSpillOpcodes(const TargetRegisterClass *RC) {
  if (SH::SMFPRRegClass.hasSubClassEq(RC))
    return {SH::SM_FST_S, SH::SM_FLD_S};
  if (SH::SMDPRRegClass.hasSubClassEq(RC))
    return {SH::SM_FST_D, SH::SM_FLD_D};
  assert(SH::SMGPRRegClass.hasSubClassEq(RC) &&
         "cannot spill this SHmedia register class");
  return {SH::SM_ST_Q, SH::SM_LD_Q};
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
