//===-- IA64MCCodeEmitter.cpp - IA-64 instruction encoder -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The encodings come from a table: for each opcode, the slot bits with all
// operand fields zero, the execution unit, and the field that each MCInst
// operand goes into. Pseudo-ops of the assembly language (mov, cmp.gt, fadd,
// shl with a count, ...) are the real instruction with fixed fields and with
// the operands in other fields, as GNU as encodes them. The table was checked
// against GNU as 2.45 for every entry.
//
//===----------------------------------------------------------------------===//

#include "IA64MCCodeEmitter.h"
#include "IA64FixupKinds.h"
#include "IA64MCAsmInfo.h"
#include "IA64MCTargetDesc.h"
#include "llvm/MC/MCContext.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/raw_ostream.h"
#include <array>

using namespace llvm;

#define DEBUG_TYPE "mccodeemitter"

namespace {

/// The slot field that an MCInst operand goes into.
enum FieldKind : uint8_t {
  End,     // No more operands.
  Skip,    // A tied or unused operand.
  R1,      // General register, bits 6-12.
  R2,      // General register, bits 13-19.
  R3,      // General register, bits 20-26.
  R3_2,    // General register r0-r3, bits 20-21 (addl).
  P1,      // Predicate, bits 6-11.
  P2,      // Predicate, bits 27-32.
  Fr1,     // FP register, bits 6-12.
  Fr2,     // FP register, bits 13-19.
  Fr3,     // FP register, bits 20-26.
  Fr4,     // FP register, bits 27-33.
  Fr23,    // FP register in both bits 13-19 and 20-26 (fmerge as mov).
  B1,      // Branch register, bits 6-8.
  B2,      // Branch register, bits 13-15.
  QP,      // Qualifying predicate, bits 0-5.
  AR3,     // Application register, bits 20-26.
  Imm8,    // Signed 8-bit immediate (A3, A8).
  Imm9a,   // Signed 9-bit increment of a store (M5): bits 6-12, 27, 36.
  Imm9b,   // Signed 9-bit increment of a load (M3): bits 13-19, 27, 36.
  Imm14,   // Signed 14-bit immediate or expression (A4).
  Imm22,   // Signed 22-bit immediate or expression (A5).
  Imm64,   // 64-bit immediate or expression (X2).
  AddImm,  // 'add rX = imm, rY': adds if imm fits 14 bits, else addl.
  Count2,  // shladd count 1-4, bits 27-28.
  ShlImm,  // 'shl rX = rY, n' as dep.z rX = rY, n, 64 - n.
  ShrImm,  // 'shr[.u] rX = rY, n' as extr[.u] rX = rY, n, 64 - n.
  ExtrPos, // extr position, bits 14-19.
  DepPos,  // dep.z position, as 63 - pos in bits 20-25.
  Len,     // extr/dep.z length - 1, bits 27-32.
  Tgt21,   // IP-relative branch target (B1, B3).
  Tgt21M,  // IP-relative target of chk.s.m (M20).
  Tgt21F,  // IP-relative target of chk.s for an FP register (M21).
  Tgt60,   // IP-relative long branch target (X3, X4).
};

struct EncInfo {
  unsigned Opcode;
  uint64_t Base;
  IA64::UnitKind Unit;
  bool IsBranch;
  std::array<FieldKind, 6> Ops;
};

using namespace IA64;

// Bases of the forms that are used more than once.
constexpr uint64_t A1Add = 0x10000000000, A4Adds = 0x10800000000,
                   A5Addl = 0x12000000000, A6Eq = 0x1c000000000,
                   A6Lt = 0x18000000000, A6Ltu = 0x1a000000000,
                   A6EqUnc = 0x1c000001000, A6EqOr = 0x1a200000000,
                   A8Eq = 0x1c800000000, A8Lt = 0x18800000000,
                   A8Ltu = 0x1a800000000, F4Eq = 0x08000000000,
                   F4Lt = 0x09000000000, F4Le = 0x08200000000,
                   F4Unord = 0x09200000000, F9MergeS = 0x00080000000,
                   F9MergeNS = 0x00088000000, I11Extr = 0x0a400000000,
                   I12DepZ = 0x0a600000000, I21MovToB = 0x00e00100000,
                   I22MovFromB = 0x00188000000, B3Call = 0x0a000000000,
                   B1Cond = 0x08000000000, X3Brl = 0x18000000000,
                   X4BrlCall = 0x1a000000000, X2Movl = 0x0c000000000,
                   WhSpnt = 1ULL << 33, WhDptk = 2ULL << 33,
                   WhDpnt = 3ULL << 33;

#define E(OPC, BASE, UNIT, ...)                                                \
  {                                                                            \
    IA64::OPC, BASE, Unit##UNIT, false, { __VA_ARGS__ }                        \
  }
// A call: the streamer ends its bundle, because the call returns to the
// next bundle.
#define CALL(OPC, BASE, UNIT, ...)                                             \
  {                                                                            \
    IA64::OPC, BASE, Unit##UNIT, true, { __VA_ARGS__ }                         \
  }

const EncInfo EncTable[] = {
    // Integer ALU (A1-A5).
    E(ADD, A1Add, A, R1, R2, R3),
    E(ADD1, 0x10008000000, A, R1, R2, R3),
    E(SUB, 0x10028000000, A, R1, R2, R3),
    E(SUB1, 0x10020000000, A, R1, R2, R3),
    E(AND, 0x10060000000, A, R1, R2, R3),
    E(ANDCM, 0x10068000000, A, R1, R2, R3),
    E(OR, 0x10070000000, A, R1, R2, R3),
    E(pOR, 0x10070000000, A, R1, R2, R3, QP),
    E(XOR, 0x10078000000, A, R1, R2, R3),
    E(SHLADD, 0x10080000000, A, R1, R2, Count2, R3),
    E(SUBIMM8, 0x10128000000, A, R1, Imm8, R3),
    E(ADDS, A4Adds, A, R1, R3, Imm14),
    E(ADDIMM14, A4Adds, A, R1, R3, Imm14),
    E(TPCADDS, A4Adds, A, R1, R3, Imm14, QP),
    E(ADDL, A5Addl, A, R1, R3_2, Imm22),
    E(ADDL_GA, A5Addl, A, R1, R3_2, Imm22),
    E(ADDL_EA, A5Addl, A, R1, R3_2, Imm22),
    E(MOVSIMM14, A5Addl, A, R1, Imm22),
    E(MOVSIMM22, A5Addl, A, R1, Imm22),
    E(ADDIMM22, 0, A, R1, R3, AddImm),
    E(CADDIMM22, 0, A, R1, R3, AddImm, QP),
    E(TPCADDIMM22, 0, A, R1, R3, AddImm, QP),
    E(PMOV, A4Adds, A, R1, R3, QP),
    E(CMOV, A4Adds, A, R1, Skip, R3, QP),
    E(MOVL, X2Movl, LX, R1, Imm64),
    E(MOVLIMM64, X2Movl, LX, R1, Imm64),
    E(MOVL_GA, X2Movl, LX, R1, Imm64),

    // Integer compares (A6, A8). The pseudo-ops swap the operands or the
    // two target predicates of cmp.eq/lt/ltu; the second target is p0.
    E(CMPEQ, A6Eq, A, P1, R2, R3),
    E(CMPNE, A6Eq, A, P2, R2, R3),
    E(CMPLT, A6Lt, A, P1, R2, R3),
    E(CMPGT, A6Lt, A, P1, R3, R2),
    E(CMPLE, A6Lt, A, P2, R3, R2),
    E(CMPGE, A6Lt, A, P2, R2, R3),
    E(CMPLTU, A6Ltu, A, P1, R2, R3),
    E(CMPGTU, A6Ltu, A, P1, R3, R2),
    E(CMPLEU, A6Ltu, A, P2, R3, R2),
    E(CMPGEU, A6Ltu, A, P2, R2, R3),
    E(BCMPEQ, A6Eq, A, P1, P2, R2, R3),
    // A8: compare an 8-bit immediate with r3. ne, ge and geu put the target
    // in the second predicate field.
    E(CMPEQI, A8Eq, A, P1, Imm8, R3),
    E(CMPNEI, A8Eq, A, P2, Imm8, R3),
    E(CMPLTI, A8Lt, A, P1, Imm8, R3),
    E(CMPGEI, A8Lt, A, P2, Imm8, R3),
    E(CMPLTUI, A8Ltu, A, P1, Imm8, R3),
    E(CMPGEUI, A8Ltu, A, P2, Imm8, R3),
    E(PCMPEQUNCR0R0, A6EqUnc, A, P1, QP),
    E(TPCMPEQR0R0, A6Eq, A, P1, Skip, QP),
    E(TPCMPNER0R0, A6Eq, A, P2, Skip, QP),
    E(TCMPNE, A6Eq, A, P2, Skip, R2, R3),
    E(TPCMPEQOR, A6EqOr, A, P1, Skip, R2, R3, QP),
    E(TPCMPNE, A6Eq, A, P2, Skip, R2, R3, QP),
    E(TPCMPEQ, A6Eq, A, P1, Skip, R2, R3, QP),
    E(PCMPEQOR, A6EqOr, A, P1, R2, R3, QP),
    // Parallel compares (A6, A7, A8): ta (bit 33) and c (bit 12) select the
    // type. A7 (tb, bit 36) compares zero (r2 = r0) with r3.
    E(CMPEQ_AND, 0x18200000000, A, P1, Skip, R2, R3),
    E(CMPNE_AND, 0x18200001000, A, P1, Skip, R2, R3),
    E(CMPEQ_OR, A6EqOr, A, P1, Skip, R2, R3),
    E(CMPNE_OR, 0x1a200001000, A, P1, Skip, R2, R3),
    E(CMPEQI_AND, 0x18a00000000, A, P1, Skip, Imm8, R3),
    E(CMPNEI_AND, 0x18a00001000, A, P1, Skip, Imm8, R3),
    E(CMPEQI_OR, 0x1aa00000000, A, P1, Skip, Imm8, R3),
    E(CMPNEI_OR, 0x1aa00001000, A, P1, Skip, Imm8, R3),
    E(CMPGTZ_AND, 0x19000000000, A, P1, Skip, R3),
    E(CMPLEZ_AND, 0x19000001000, A, P1, Skip, R3),
    E(CMPGEZ_AND, 0x19200000000, A, P1, Skip, R3),
    E(CMPLTZ_AND, 0x19200001000, A, P1, Skip, R3),
    E(CMPGTZ_OR, 0x1b000000000, A, P1, Skip, R3),
    E(CMPLEZ_OR, 0x1b000001000, A, P1, Skip, R3),
    E(CMPGEZ_OR, 0x1b200000000, A, P1, Skip, R3),
    E(CMPLTZ_OR, 0x1b200001000, A, P1, Skip, R3),
    E(PCLR, 0x18200001000, A, P1, Skip, QP),
    E(PSET, A6EqOr, A, P1, Skip, QP),
    E(PCMPEQUNC, A6EqUnc, A, P1, R2, R3, QP),
    E(PCMPNE, A6Eq, A, P2, R2, R3, QP),
    E(TPCMPIMM8NE, A8Eq, A, P2, Skip, Imm8, R3, QP),

    // Integer I-unit operations.
    E(SXT1, 0x000a0000000, I, R1, R3),
    E(ZXT1, 0x00080000000, I, R1, R3),
    E(SXT2, 0x000a8000000, I, R1, R3),
    E(ZXT2, 0x00088000000, I, R1, R3),
    E(SXT4, 0x000b0000000, I, R1, R3),
    E(ZXT4, 0x00090000000, I, R1, R3),
    E(MIX1L, 0x0e8a0000000, I, R1, R2, R3),
    E(MIX2L, 0x0eaa0000000, I, R1, R2, R3),
    E(MIX4L, 0x0f8a0000000, I, R1, R2, R3),
    E(MIX1R, 0x0e880000000, I, R1, R2, R3),
    E(MIX2R, 0x0ea80000000, I, R1, R2, R3),
    E(MIX4R, 0x0f880000000, I, R1, R2, R3),
    // Integer multimedia (A9, I1, I2, I5, I7, I3, I4).
    // Parallel FP (paired single). Bases from GNU as 2.45.
    E(FPMA, 0x13000000000, F, Fr1, Fr3, Fr4, Fr2),
    E(FPMS, 0x17000000000, F, Fr1, Fr3, Fr4, Fr2),
    E(FPNMA, 0x1b000000000, F, Fr1, Fr3, Fr4, Fr2),
    E(FPMPY, 0x13000000000, F, Fr1, Fr3, Fr4),
    E(FPABS, 0x02080000000, F, Fr1, Fr3),
    E(FPNEG, 0x02088000000, F, Fr1, Fr23),
    E(FPNEGABS, 0x02088000000, F, Fr1, Fr3),
    E(FPCVTFXTRUNC, 0x020d0000000, F, Fr1, Fr2),
    E(FPCVTFXUTRUNC, 0x020d8000000, F, Fr1, Fr2),
    E(FPMAX, 0x020a8000000, F, Fr1, Fr2, Fr3),
    E(FPMIN, 0x020a0000000, F, Fr1, Fr2, Fr3),
    E(FPMERGES, 0x02080000000, F, Fr1, Fr2, Fr3),
    E(FPMERGENS, 0x02088000000, F, Fr1, Fr2, Fr3),
    E(FPACK, 0x00140000000, F, Fr1, Fr2, Fr3),
    E(FSWAP, 0x001a0000000, F, Fr1, Fr2, Fr3),
    E(FPCMPEQ, 0x02180000000, F, Fr1, Fr2, Fr3),
    E(FPCMPLT, 0x02188000000, F, Fr1, Fr2, Fr3),
    E(FPCMPLE, 0x02190000000, F, Fr1, Fr2, Fr3),
    E(FPCMPUNORD, 0x02198000000, F, Fr1, Fr2, Fr3),
    E(FPCMPNEQ, 0x021a0000000, F, Fr1, Fr2, Fr3),
    E(FPCMPNLT, 0x021a8000000, F, Fr1, Fr2, Fr3),
    E(FPCMPNLE, 0x021b0000000, F, Fr1, Fr2, Fr3),
    E(FPCMPORD, 0x021b8000000, F, Fr1, Fr2, Fr3),
    E(GETFS, 0x08788000000, M, R1, Fr2),
    E(SETFS, 0x0c788000000, M, Fr1, R2),
    E(LDF8I, 0x0c040000000, M, Fr1, R3),
    E(STF8I, 0x0cc40000000, M, R3, Fr2),
    E(PADD1, 0x10400000000, A, R1, R2, R3),
    E(PADD2, 0x10600000000, A, R1, R2, R3),
    E(PADD4, 0x11400000000, A, R1, R2, R3),
    E(PADD1_SSS, 0x10408000000, A, R1, R2, R3),
    E(PADD1_UUU, 0x10410000000, A, R1, R2, R3),
    E(PADD2_SSS, 0x10608000000, A, R1, R2, R3),
    E(PADD2_UUU, 0x10610000000, A, R1, R2, R3),
    E(PSUB1, 0x10420000000, A, R1, R2, R3),
    E(PSUB2, 0x10620000000, A, R1, R2, R3),
    E(PSUB4, 0x11420000000, A, R1, R2, R3),
    E(PSUB1_SSS, 0x10428000000, A, R1, R2, R3),
    E(PSUB1_UUU, 0x10430000000, A, R1, R2, R3),
    E(PSUB2_SSS, 0x10628000000, A, R1, R2, R3),
    E(PSUB2_UUU, 0x10630000000, A, R1, R2, R3),
    E(PAVG1, 0x10450000000, A, R1, R2, R3),
    E(PAVG2, 0x10650000000, A, R1, R2, R3),
    E(PCMP1EQ, 0x10520000000, A, R1, R2, R3),
    E(PCMP1GT, 0x10528000000, A, R1, R2, R3),
    E(PCMP2EQ, 0x10720000000, A, R1, R2, R3),
    E(PCMP2GT, 0x10728000000, A, R1, R2, R3),
    E(PCMP4EQ, 0x11520000000, A, R1, R2, R3),
    E(PCMP4GT, 0x11528000000, A, R1, R2, R3),
    E(PMIN1U, 0x0e810000000, I, R1, R2, R3),
    E(PMAX1U, 0x0e850000000, I, R1, R2, R3),
    E(PMIN2, 0x0ea30000000, I, R1, R2, R3),
    E(PMAX2, 0x0ea70000000, I, R1, R2, R3),
    E(PSAD1, 0x0e8b0000000, I, R1, R2, R3),
    E(PMPYSHR2U, 0x0e210000000, I, R1, R2, R3),
    E(PSHL2, 0x0e240000000, I, R1, R2, R3),
    E(PSHL4, 0x0f040000000, I, R1, R2, R3),
    E(PSHR2, 0x0e220000000, I, R1, R3, R2),
    E(PSHR4, 0x0f020000000, I, R1, R3, R2),
    E(PSHR2U, 0x0e200000000, I, R1, R3, R2),
    E(PSHR4U, 0x0f000000000, I, R1, R3, R2),
    E(MUX1BRCST, 0x0eca0000000, I, R1, R2),
    E(MUX2SPLAT, 0x0eea0000000, I, R1, R2),
    E(POPCNT, 0x0e690000000, I, R1, R3),
    E(SHL, 0x0f240000000, I, R1, R2, R3),
    E(SHRU, 0x0f200000000, I, R1, R3, R2),
    E(SHRS, 0x0f220000000, I, R1, R3, R2),
    E(SHLI, I12DepZ, I, R1, R2, ShlImm),
    E(SHRUI, I11Extr, I, R1, R3, ShrImm),
    E(SHRSI, I11Extr | 0x2000, I, R1, R3, ShrImm),
    E(EXTRU, I11Extr, I, R1, R3, ExtrPos, Len),
    E(DEPZ, I12DepZ, I, R1, R2, DepPos, Len),
    E(SPILL_ALL_PREDICATES_TO_GR, 0x00198000000, I, R1),
    E(FILL_ALL_PREDICATES_FROM_GR, 0x016ff001fc0, I, R2),
    E(MOV_TO_BR, I21MovToB, I, B1, R2),
    E(MOV_TO_AR_PFS, 0x00150000000, I, AR3, R2),
    E(MOV_TO_AR_CCV, 0x02150000000 | (uint64_t(32) << 20), M, R2),
    E(MOV_TO_AR_LC, 0x00150000000 | (uint64_t(65) << 20), I, R2),
    E(MOV_FROM_AR_LC, 0x00190000000 | (uint64_t(65) << 20), I, R1),
    E(MOV_TO_AR_EC, 0x00150000000 | (uint64_t(66) << 20), I, R2),
    // I24 with imm44 = 0x10000: the imm27a field (bits 6-32) holds bit 16.
    E(MOV_TO_PR_ROT_P16, 0x00400000040, I, End),
    // I23 with mask17 = 0x10000: the mask bit 16 is the s field (bit 36).
    E(FILL_ROTATING_PREDICATES_FROM_GR, 0x01600000000, I, R2),

    // Memory (M-unit).
    E(LD1, 0x08000000000, M, R1, R3),
    E(LD2, 0x08040000000, M, R1, R3),
    E(LD4, 0x08080000000, M, R1, R3),
    E(LD8, 0x080c0000000, M, R1, R3),
    E(LDF4, 0x0c080000000, M, Fr1, R3),
    E(LDF8, 0x0c0c0000000, M, Fr1, R3),
    // Advanced loads (x6 0x08-0x0b) and check loads with .clr (x6 0x20-0x23).
    E(LD1_A, 0x08200000000, M, R1, R3),
    E(LD2_A, 0x08240000000, M, R1, R3),
    E(LD4_A, 0x08280000000, M, R1, R3),
    E(LD8_A, 0x082c0000000, M, R1, R3),
    E(LD1_SA, 0x08300000000, M, R1, R3),
    E(LD2_SA, 0x08340000000, M, R1, R3),
    E(LD4_SA, 0x08380000000, M, R1, R3),
    E(LD8_SA, 0x083c0000000, M, R1, R3),
    E(LDF4_SA, 0x0c380000000, M, Fr1, R3),
    E(LDF8_SA, 0x0c3c0000000, M, Fr1, R3),
    E(LD1_S, 0x08100000000, M, R1, R3),
    E(LD2_S, 0x08140000000, M, R1, R3),
    E(LD4_S, 0x08180000000, M, R1, R3),
    E(LD8_S, 0x081c0000000, M, R1, R3),
    E(LDF4_S, 0x0c180000000, M, Fr1, R3),
    E(LDF8_S, 0x0c1c0000000, M, Fr1, R3),
    E(LDF4_A, 0x0c280000000, M, Fr1, R3),
    E(LDF8_A, 0x0c2c0000000, M, Fr1, R3),
    E(LD1_C, 0x08800000000, M, R1, Skip, R3),
    E(LD2_C, 0x08840000000, M, R1, Skip, R3),
    E(LD4_C, 0x08880000000, M, R1, Skip, R3),
    E(LD8_C, 0x088c0000000, M, R1, Skip, R3),
    E(LDF4_C, 0x0c880000000, M, Fr1, Skip, R3),
    E(LDF8_C, 0x0c8c0000000, M, Fr1, Skip, R3),
    E(LDFE, 0x0c000000000, M, Fr1, R3),
    E(LDF_FILL, 0x0c6c0000000, M, Fr1, R3),
    E(ST1, 0x08c00000000, M, R3, R2),
    E(ST2, 0x08c40000000, M, R3, R2),
    E(ST4, 0x08c80000000, M, R3, R2),
    E(ST8, 0x08cc0000000, M, R3, R2),
    E(STF4, 0x0cc80000000, M, R3, Fr2),
    E(STF8, 0x0ccc0000000, M, R3, Fr2),
    // lfetch (M13): the hint in bits 28-29, .excl in x6 bit 30.
    E(LFETCH, 0x0cb00000000, M, R3),
    E(LFETCH_NT1, 0x0cb10000000, M, R3),
    E(LFETCH_NT2, 0x0cb20000000, M, R3),
    E(LFETCH_NTA, 0x0cb30000000, M, R3),
    E(LFETCH_EXCL, 0x0cb40000000, M, R3),
    E(LFETCH_EXCL_NT1, 0x0cb50000000, M, R3),
    E(LFETCH_EXCL_NT2, 0x0cb60000000, M, R3),
    E(LFETCH_EXCL_NTA, 0x0cb70000000, M, R3),
    // Post-increment forms: opcode 5 (integer) or 7 (FP), the same x6. The
    // first result (the new address) is tied to the address input.
    E(LD1_POST, 0x0a000000000, M, R1, Skip, R3, Imm9b),
    E(LD2_POST, 0x0a040000000, M, R1, Skip, R3, Imm9b),
    E(LD4_POST, 0x0a080000000, M, R1, Skip, R3, Imm9b),
    E(LD8_POST, 0x0a0c0000000, M, R1, Skip, R3, Imm9b),
    E(LDF4_POST, 0x0e080000000, M, Fr1, Skip, R3, Imm9b),
    E(LDF8_POST, 0x0e0c0000000, M, Fr1, Skip, R3, Imm9b),
    E(LD1_S_POST, 0x0a100000000, M, R1, Skip, R3, Imm9b),
    E(LD2_S_POST, 0x0a140000000, M, R1, Skip, R3, Imm9b),
    E(LD4_S_POST, 0x0a180000000, M, R1, Skip, R3, Imm9b),
    E(LD8_S_POST, 0x0a1c0000000, M, R1, Skip, R3, Imm9b),
    E(LDF4_S_POST, 0x0e180000000, M, Fr1, Skip, R3, Imm9b),
    E(LDF8_S_POST, 0x0e1c0000000, M, Fr1, Skip, R3, Imm9b),
    E(CHK_S_GR, 0x02200000000, M, QP, R2, Tgt21M),  // M20.
    E(CHK_S_FR, 0x02600000000, M, QP, Fr2, Tgt21F), // M21.
    E(ST1_POST, 0x0ac00000000, M, Skip, R3, R2, Imm9a),
    E(ST2_POST, 0x0ac40000000, M, Skip, R3, R2, Imm9a),
    E(ST4_POST, 0x0ac80000000, M, Skip, R3, R2, Imm9a),
    E(ST8_POST, 0x0acc0000000, M, Skip, R3, R2, Imm9a),
    E(STF4_POST, 0x0ec80000000, M, Skip, R3, Fr2, Imm9a),
    E(STF8_POST, 0x0ecc0000000, M, Skip, R3, Fr2, Imm9a),
    E(STFE, 0x0cc00000000, M, R3, Fr2),
    E(STF_SPILL, 0x0cec0000000, M, R3, Fr2),
    E(CMPXCHG1, 0x08008000000, M, R1, R3, R2),
    E(CMPXCHG2, 0x08048000000, M, R1, R3, R2),
    E(CMPXCHG4, 0x08088000000, M, R1, R3, R2),
    E(CMPXCHG8, 0x080c8000000, M, R1, R3, R2),
    E(MF, 0x00110000000, M, End),
    E(GETFSIG, 0x08708000000, M, R1, Fr2),
    E(GETFSIGD, 0x08708000000, M, R1, Fr2),
    E(GETFD, 0x087c8000000, M, R1, Fr2),
    E(SETFSIG, 0x0c708000000, M, Fr1, R2),
    E(SETFSIGD, 0x0c708000000, M, Fr1, R2),
    E(SETFD, 0x0c7c8000000, M, Fr1, R2),

    // Floating point (F-unit). fadd/fsub/fmpy/fnorm/fcvt.xuf are fma/fms
    // with f1 (+1.0) or f0 (+0.0) in a fixed field.
    E(FADD, 0x10008000000, F, Fr1, Fr3, Fr2),
    E(FADDS, 0x11008000000, F, Fr1, Fr3, Fr2),
    E(FADDD, 0x12008000000, F, Fr1, Fr3, Fr2),
    E(FSUB, 0x14008000000, F, Fr1, Fr3, Fr2),
    E(FSUBS, 0x15008000000, F, Fr1, Fr3, Fr2),
    E(FSUBD, 0x16008000000, F, Fr1, Fr3, Fr2),
    E(FMPY, 0x10000000000, F, Fr1, Fr3, Fr4),
    E(FMPYS, 0x11000000000, F, Fr1, Fr3, Fr4),
    E(FMPYD, 0x12000000000, F, Fr1, Fr3, Fr4),
    E(FMA, 0x10000000000, F, Fr1, Fr3, Fr4, Fr2),
    E(FMAS, 0x11000000000, F, Fr1, Fr3, Fr4, Fr2),
    E(FMAD, 0x12000000000, F, Fr1, Fr3, Fr4, Fr2),
    E(FMS, 0x14000000000, F, Fr1, Fr3, Fr4, Fr2),
    E(FMSS, 0x15000000000, F, Fr1, Fr3, Fr4, Fr2),
    E(FMSD, 0x16000000000, F, Fr1, Fr3, Fr4, Fr2),
    E(FNMA, 0x18000000000, F, Fr1, Fr3, Fr4, Fr2),
    E(FNMAS, 0x19000000000, F, Fr1, Fr3, Fr4, Fr2),
    E(FNMAD, 0x1a000000000, F, Fr1, Fr3, Fr4, Fr2),
    E(CFMAS1, 0x10400000000, F, Fr1, Fr3, Fr4, Fr2, QP),
    E(CFMADS0, 0x12000000000, F, Fr1, Fr3, Fr4, Fr2, QP),
    E(CFMADS1, 0x12400000000, F, Fr1, Fr3, Fr4, Fr2, QP),
    E(CFNMAS1, 0x18400000000, F, Fr1, Fr3, Fr4, Fr2, QP),
    E(CFNMADS1, 0x1a400000000, F, Fr1, Fr3, Fr4, Fr2, QP),
    E(TCFMAS1, 0x10400000000, F, Fr1, Skip, Fr3, Fr4, Fr2, QP),
    E(TCFMADS0, 0x12000000000, F, Fr1, Skip, Fr3, Fr4, Fr2, QP),
    E(XMAL, 0x1d000000000, F, Fr1, Fr3, Fr4, Fr2),
    E(XMALD, 0x1d000000000, F, Fr1, Fr3, Fr4, Fr2),
    E(XMAHD, 0x1dc00000000, F, Fr1, Fr3, Fr4, Fr2),
    E(XMAHUD, 0x1d800000000, F, Fr1, Fr3, Fr4, Fr2),
    E(FNORMD, 0x12008000000, F, Fr1, Fr3),
    E(FNORMS, 0x11008000000, F, Fr1, Fr3),
    E(FCVTXUF, 0x10008000000, F, Fr1, Fr3),
    E(FCVTXUFS1, 0x10408000000, F, Fr1, Fr3),
    E(FCVTXF, 0x000e0000000, F, Fr1, Fr2),
    E(FCVTFX, 0x000c0000000, F, Fr1, Fr2),
    E(FCVTFXU, 0x000c8000000, F, Fr1, Fr2),
    E(FCVTFXTRUNC, 0x000d0000000, F, Fr1, Fr2),
    E(FCVTFXUTRUNC, 0x000d8000000, F, Fr1, Fr2),
    E(FCVTFXTRUNCS1, 0x004d0000000, F, Fr1, Fr2),
    E(FCVTFXUTRUNCS1, 0x004d8000000, F, Fr1, Fr2),
    E(FRCPAS0, 0x00200000000, F, Fr1, P2, Fr2, Fr3),
    E(FRCPAS1, 0x00600000000, F, Fr1, P2, Fr2, Fr3),
    E(FMOV, F9MergeS, F, Fr1, Fr23),
    E(PFMOV, F9MergeS, F, Fr1, Fr23, QP),
    E(CFMOV, F9MergeS, F, Fr1, Skip, Fr23, QP),
    E(FABS, F9MergeS, F, Fr1, Fr3),
    E(FNEG, F9MergeNS, F, Fr1, Fr23),
    E(FNEGABS, F9MergeNS, F, Fr1, Fr3),
    E(FCMPEQ, F4Eq, F, P1, Fr2, Fr3),
    E(FCMPNE, F4Eq, F, P2, Fr2, Fr3),
    E(FCMPLT, F4Lt, F, P1, Fr2, Fr3),
    E(FCMPGT, F4Lt, F, P1, Fr3, Fr2),
    E(FCMPNLT, F4Lt, F, P2, Fr2, Fr3),
    E(FCMPNGT, F4Lt, F, P2, Fr3, Fr2),
    E(FCMPLE, F4Le, F, P1, Fr2, Fr3),
    E(FCMPGE, F4Le, F, P1, Fr3, Fr2),
    E(FCMPNLE, F4Le, F, P2, Fr2, Fr3),
    E(FCMPNGE, F4Le, F, P2, Fr3, Fr2),
    E(FCMPUNORD, F4Unord, F, P1, Fr2, Fr3),
    E(FCMPORD, F4Unord, F, P2, Fr2, Fr3),

    // Branches. The hints are .sptk and .few, except br.ret (.many).
    E(RET, 0x00108001100, B, End),
    E(BRINDIRECT, 0x00100000000, B, B2),
    CALL(BRCALL_INDIRECT, 0x02100000000, B, B2),
    CALL(BRCALL, B3Call, B, Tgt21),
    CALL(BRCALL_IPREL_GA, B3Call, B, Tgt21),
    CALL(BRCALL_IPREL_ES, B3Call, B, Tgt21),
    CALL(BRCOND_CALL, B3Call, B, QP, Tgt21),
    E(BRCOND_NOTCALL, B1Cond, B, QP, Tgt21),
    E(BR_NOTCALL, B1Cond, B, Tgt21),
    E(BR_CLOOP, B1Cond | (5 << 6), B, Tgt21), // B2, btype 5.
    // The branch hint is the wh field, bits 33-34: 0 .sptk, 1 .spnt,
    // 2 .dptk, 3 .dpnt.
    E(BR_CEXIT, B1Cond | (6 << 6) | WhSpnt, B, Tgt21), // B2, btype 6.
    E(BR_CTOP, B1Cond | (7 << 6), B, Tgt21),           // B2, btype 7.
    E(BR_WTOP, B1Cond | (3 << 6), B, QP, Tgt21),       // B2, btype 3.
    E(CLRRRB, 0x00020000000, B, End),                  // B8.
    E(BRCOND_NOTCALL_SPNT, B1Cond | WhSpnt, B, QP, Tgt21),
    E(BRCOND_NOTCALL_DPTK, B1Cond | WhDptk, B, QP, Tgt21),
    E(BRCOND_NOTCALL_DPNT, B1Cond | WhDpnt, B, QP, Tgt21),
    E(BRL_NOTCALL, X3Brl, LX, Tgt60),
    E(BRLCOND_NOTCALL, X3Brl, LX, QP, Tgt60),
    CALL(BRLCOND_CALL, X4BrlCall, LX, QP, Tgt60),
};

#undef E
#undef CALL

/// Find the table entry of \p Opcode, or null.
const EncInfo *lookup(unsigned Opcode) {
  static const std::array<const EncInfo *, IA64::INSTRUCTION_LIST_END> Index =
      [] {
        std::array<const EncInfo *, IA64::INSTRUCTION_LIST_END> A{};
        for (const EncInfo &E : EncTable)
          A[E.Opcode] = &E;
        return A;
      }();
  return Opcode < Index.size() ? Index[Opcode] : nullptr;
}

/// True if \p Reg is an FP register.
bool isFPReg(MCRegister Reg) { return Reg >= IA64::F0 && Reg <= IA64::F127; }

} // end anonymous namespace

/// Get the unit and the slot rules of opcode \p Opc from the encoding table.
/// A MOV uses the unit of the form that its registers select.
bool llvm::IA64::getSlotNeed(unsigned Opc, unsigned Dst, unsigned Src,
                             SlotNeed &Out) {
  Out = SlotNeed();
  // A predicated form or a compare with two targets uses the unit of its
  // base instruction.
  if (const IA64PredForm *P = getPredFormByPred(Opc))
    Opc = P->Base;
  else if (const IA64PairForm *P = getPairFormByPair(Opc))
    Opc = P->Base;
  if (Opc == IA64::ALLOC) {
    Out.Unit = UnitM;
    return true;
  }
  if (Opc == IA64::MOV) {
    if (isFPReg(Dst))
      Out.Unit = UnitF;
    else if (Src == IA64::rp || Dst == IA64::rp)
      Out.Unit = UnitI;
    else
      Out.Unit = UnitA;
    return true;
  }
  const EncInfo *Info = lookup(Opc);
  if (!Info)
    return false;
  Out.Unit = Info->Unit;
  Out.IsBranch = Info->IsBranch;
  Out.LastSlot = Opc == IA64::BR_CLOOP || Opc == IA64::BR_CEXIT ||
                 Opc == IA64::BR_CTOP || Opc == IA64::BR_WTOP;
  return true;
}

unsigned IA64MCCodeEmitter::regNum(MCRegister Reg) const {
  if (Reg >= IA64::out0 && Reg <= IA64::out7)
    return OutBase + (Reg - IA64::out0);
  return MRI.getEncodingValue(Reg);
}

IA64EncodedInst IA64MCCodeEmitter::encodeSlot(const MCInst &MI) const {
  IA64EncodedInst Out;
  unsigned Opc = MI.getOpcode();

  // An instruction from the assembly parser: it is encoded already.
  if (Opc == IA64::RAWSLOT) {
    Out.Unit = UnitKind(MI.getOperand(0).getImm());
    Out.Slot = uint64_t(MI.getOperand(1).getImm()) & SlotMask;
    Out.LSlot = uint64_t(MI.getOperand(2).getImm()) & SlotMask;
    // Operand 3: bit 0 is a call (IsBranch), bit 1 a loop branch (LastSlot).
    Out.IsBranch = MI.getOperand(3).getImm() & 1;
    Out.LastSlot = MI.getOperand(3).getImm() & 2;
    for (unsigned I = 4, E = MI.getNumOperands(); I + 1 < E; I += 2)
      Out.Fixups.push_back({MI.getOperand(I + 1).getExpr(),
                            MCFixupKind(MI.getOperand(I).getImm())});
    return Out;
  }

  // A predicated form (IA64PredForms): encode its base instruction, without
  // the old value of the result (operand OldIdx) and the predicate (the last
  // operand). Then put the predicate in the qualifying predicate field. An
  // L+X instruction has this field in the X slot, which is Out.Slot.
  if (const IA64::IA64PredForm *P = IA64::getPredFormByPred(Opc)) {
    MCInst Base;
    Base.setOpcode(P->Base);
    unsigned NumOps = MI.getNumOperands();
    for (unsigned I = 0; I + 1 < NumOps; ++I)
      if (!P->OldIdx || I != P->OldIdx)
        Base.addOperand(MI.getOperand(I));
    IA64EncodedInst Enc = encodeSlot(Base);
    Enc.Slot |= field(regNum(MI.getOperand(NumOps - 1).getReg()), 0, 6);
    return Enc;
  }

  // A compare with two targets (IA64PairForms): encode the one-target
  // compare without the second target (operand 1). Then put the second
  // target in the predicate field that the one-target compare does not use.
  if (const IA64::IA64PairForm *P = IA64::getPairFormByPair(Opc)) {
    MCInst Base;
    Base.setOpcode(P->Base);
    for (unsigned I = 0, E = MI.getNumOperands(); I != E; ++I)
      if (I != 1)
        Base.addOperand(MI.getOperand(I));
    IA64EncodedInst Enc = encodeSlot(Base);
    bool FirstInP1 = lookup(P->Base)->Ops[0] == P1;
    Enc.Slot |= field(regNum(MI.getOperand(1).getReg()), FirstInP1 ? 27 : 6, 6);
    return Enc;
  }

  // The unit and the slot rules come from getSlotNeed, which the code
  // generator also uses to count bundles.
  MCRegister Dst, Src;
  if (Opc == IA64::MOV) {
    Dst = MI.getOperand(0).getReg();
    Src = MI.getOperand(1).getReg();
  }
  if (!getSlotNeed(Opc, Dst.id(), Src.id(), Out))
    reportUnsupportedInst(MI);

  // 'alloc rX = ar.pfs, i, l, o, r': sof = i + l + o, sol = i + l, sor = r/8.
  // It also sets the frame that out0-out7 name until the next alloc.
  if (Opc == IA64::ALLOC) {
    int64_t I = MI.getOperand(1).getImm(), L = MI.getOperand(2).getImm(),
            O = MI.getOperand(3).getImm(), R = MI.getOperand(4).getImm();
    unsigned D = regNum(MI.getOperand(0).getReg());
    OutBase = 32 + I + L;
    Out.Slot = 0x02c00000000ULL | field(D, 6, 7) | field(I + L + O, 13, 7) |
               field(I + L, 20, 7) | field(R >> 3, 27, 4);
    return Out;
  }

  // 'mov' between any two registers that copyPhysReg and frame lowering use:
  // general (adds rX = 0, rY), FP (fmerge.s fX = fY, fY), and the return
  // pointer b0 (rp) in either direction.
  if (Opc == IA64::MOV) {
    if (Out.Unit == UnitF) {
      unsigned S = regNum(Src);
      Out.Slot = F9MergeS | field(regNum(Dst), 6, 7) | field(S, 13, 7) |
                 field(S, 20, 7);
    } else if (Src == IA64::rp) {
      Out.Slot = I22MovFromB | field(regNum(Dst), 6, 7);
    } else if (Dst == IA64::rp) {
      Out.Slot = I21MovToB | field(regNum(Src), 13, 7);
    } else {
      Out.Slot = A4Adds | field(regNum(Dst), 6, 7) | field(regNum(Src), 20, 7);
    }
    return Out;
  }

  const EncInfo *Info = lookup(Opc);
  uint64_t V = Info->Base;
  uint64_t L = 0;

  // Add a fixup for an expression operand.
  auto addFixup = [&](const MCExpr *Expr, unsigned Kind) {
    Out.Fixups.push_back({Expr, MCFixupKind(Kind)});
  };

  for (unsigned I = 0, E = Info->Ops.size(); I != E && Info->Ops[I] != End;
       ++I) {
    FieldKind K = Info->Ops[I];
    if (K == Skip)
      continue;
    if (I >= MI.getNumOperands())
      reportUnsupportedOperand(MI, I);
    const MCOperand &MO = MI.getOperand(I);
    switch (K) {
    case R1:
    case Fr1:
      V |= field(regNum(MO.getReg()), 6, 7);
      break;
    case R2:
    case Fr2:
      V |= field(regNum(MO.getReg()), 13, 7);
      break;
    case R3:
    case Fr3:
    case AR3:
      V |= field(regNum(MO.getReg()), 20, 7);
      break;
    case Fr4:
      V |= field(regNum(MO.getReg()), 27, 7);
      break;
    case Fr23: {
      unsigned N = regNum(MO.getReg());
      V |= field(N, 13, 7) | field(N, 20, 7);
      break;
    }
    case R3_2: {
      unsigned N = regNum(MO.getReg());
      if (N > 3)
        Ctx.reportError(MI.getLoc(), "addl: the register must be r0-r3");
      V |= field(N, 20, 2);
      break;
    }
    case P1:
      V |= field(regNum(MO.getReg()), 6, 6);
      break;
    case P2:
      V |= field(regNum(MO.getReg()), 27, 6);
      break;
    case QP:
      V |= field(regNum(MO.getReg()), 0, 6);
      break;
    case B1:
      V |= field(regNum(MO.getReg()), 6, 3);
      break;
    case B2:
      V |= field(regNum(MO.getReg()), 13, 3);
      break;
    case Imm8:
      V |= encodeImm8(MO.getImm());
      break;
    case Imm9a:
    case Imm9b: {
      uint64_t Imm = uint64_t(MO.getImm()) & 0x1ff;
      V |= field(Imm & 0x7f, K == Imm9a ? 6 : 13, 7) |
           field((Imm >> 7) & 1, 27, 1) | field(Imm >> 8, 36, 1);
      break;
    }
    case Imm14:
      if (MO.isImm())
        V |= encodeImm14(MO.getImm());
      else
        addFixup(MO.getExpr(), IA64::fixup_ia64_imm14);
      break;
    case Imm22:
      if (MO.isImm())
        V |= encodeImm22(MO.getImm());
      else
        addFixup(MO.getExpr(), IA64::fixup_ia64_imm22);
      break;
    case Imm64:
      if (MO.isImm()) {
        V |= encodeImm64X(MO.getImm());
        L = encodeImm64L(MO.getImm());
      } else {
        addFixup(MO.getExpr(), IA64::fixup_ia64_imm64);
      }
      break;
    case AddImm: {
      // The register is already in bits 20-26 (R3). A 14-bit immediate fits
      // adds; else addl, which takes r0-r3 only.
      int64_t Imm = MO.getImm();
      if (isInt<14>(Imm)) {
        V |= A4Adds | encodeImm14(Imm);
      } else {
        if (((V >> 20) & 0x7f) > 3)
          Ctx.reportError(MI.getLoc(),
                          "add: the immediate does not fit 14 bits and the "
                          "register is not r0-r3");
        V = (V & ~field(~uint64_t(0), 20, 7)) | field((V >> 20) & 3, 20, 2) |
            A5Addl | encodeImm22(Imm);
      }
      break;
    }
    case Count2:
      V |= field(MO.getImm() - 1, 27, 2);
      break;
    case ShlImm: {
      int64_t N = MO.getImm();
      V |= field(63 - N, 20, 6) | field(63 - N, 27, 6);
      break;
    }
    case ShrImm: {
      int64_t N = MO.getImm();
      V |= field(N, 14, 6) | field(63 - N, 27, 6);
      break;
    }
    case ExtrPos:
      V |= field(MO.getImm(), 14, 6);
      break;
    case DepPos:
      V |= field(63 - MO.getImm(), 20, 6);
      break;
    case Len:
      V |= field(MO.getImm() - 1, 27, 6);
      break;
    case Tgt21:
      addFixup(MO.getExpr(), IA64::fixup_ia64_pcrel21b);
      break;
    case Tgt21M:
      addFixup(MO.getExpr(), IA64::fixup_ia64_pcrel21m);
      break;
    case Tgt21F:
      addFixup(MO.getExpr(), IA64::fixup_ia64_pcrel21f);
      break;
    case Tgt60:
      addFixup(MO.getExpr(), IA64::fixup_ia64_pcrel60b);
      break;
    case End:
    case Skip:
      break;
    }
  }
  Out.Slot = V & SlotMask;
  Out.LSlot = L;
  return Out;
}

void IA64MCCodeEmitter::encodeInstruction(const MCInst &MI,
                                          SmallVectorImpl<char> &CB,
                                          SmallVectorImpl<MCFixup> &Fixups,
                                          const MCSubtargetInfo &STI) const {
  if (MI.getOpcode() != IA64::BUNDLE128)
    report_fatal_error("IA-64: instructions must go through IA64ELFStreamer");

  // Operands: template, slot 0, slot 1, slot 2, then (kind | slot << 16,
  // expression) for each fixup.
  uint8_t Bundle[16];
  writeBundle(Bundle, MI.getOperand(0).getImm(), MI.getOperand(1).getImm(),
              MI.getOperand(2).getImm(), MI.getOperand(3).getImm());
  size_t Start = CB.size();
  CB.append(reinterpret_cast<const char *>(Bundle),
            reinterpret_cast<const char *>(Bundle) + 16);
  for (unsigned I = 4, E = MI.getNumOperands(); I + 1 < E; I += 2) {
    uint64_t KS = MI.getOperand(I).getImm();
    unsigned Kind = KS & 0xffff, Slot = KS >> 16;
    bool PCRel = Kind == IA64::fixup_ia64_pcrel21b ||
                 Kind == IA64::fixup_ia64_pcrel21m ||
                 Kind == IA64::fixup_ia64_pcrel21f ||
                 Kind == IA64::fixup_ia64_pcrel60b;
    Fixups.push_back(MCFixup::create(Start + Slot,
                                     MI.getOperand(I + 1).getExpr(),
                                     MCFixupKind(Kind), PCRel));
  }
}

MCCodeEmitter *llvm::createIA64MCCodeEmitter(const MCInstrInfo & /*MCII*/,
                                             MCContext &Ctx) {
  return new IA64MCCodeEmitter(*Ctx.getRegisterInfo(), Ctx);
}
