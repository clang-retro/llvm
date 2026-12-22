//===-- SuperHRegisterInfo.td - SuperH registers -----------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SuperH registers and register classes.
//
// The HWEncoding of a register is the value in its instruction field:
//  - rN, rN_bank, frN: N (4 or 3 bits).
//  - drN: N (an even number); xdN: N + 1 (an odd number). The pair moves
//    (fmov with FPSCR.SZ = 1) use bit 0 to select the XF bank.
//  - fvN: N / 4 (2 bits).
//
//===----------------------------------------------------------------------===//

class SHReg<bits<16> Enc, string N, list<string> Alt = []> : Register<N> {
  let HWEncoding = Enc;
  let Namespace = "SH";
  let AltNames = Alt;
}

class SHRegWithSubRegs<bits<16> Enc, string N, list<Register> Subs,
                       list<SubRegIndex> Idx>
    : RegisterWithSubRegs<N, Subs> {
  let HWEncoding = Enc;
  let Namespace = "SH";
  let SubRegIndices = Idx;
  let CoveredBySubRegs = 1;
}

let Namespace = "SH" in {
// The halves of a double register. The first register of a pair holds the
// most significant word.
def sub_fhi : SubRegIndex<32>;
def sub_flo : SubRegIndex<32, 32>;
// The elements of a vector register.
def sub_fv0 : SubRegIndex<32>;
def sub_fv1 : SubRegIndex<32, 32>;
def sub_fv2 : SubRegIndex<32, 64>;
def sub_fv3 : SubRegIndex<32, 96>;
}

//===----------------------------------------------------------------------===//
// General registers
//===----------------------------------------------------------------------===//

foreach I = 0-15 in
  def R#I : SHReg<I, "r"#I>, DwarfRegNum<[I]>;

// The SH-5 has 64 general registers in SHmedia mode. r0 to r15 are the
// registers of SHcompact mode.
foreach I = 16-63 in
  def R#I : SHReg<I, "r"#I>;

// The banked registers of privileged mode (SH-3 and later).
foreach I = 0-7 in
  def R#I#_BANK : SHReg<I, "r"#I#"_bank">;

//===----------------------------------------------------------------------===//
// Control and system registers
//===----------------------------------------------------------------------===//

// The T bit of SR. Compares, carries and tests write it; conditional
// branches and movt read it. It is a register of its own so that code
// generation sees the data flow.
def T : SHReg<0, "t">;
// The M, Q and S bits of SR (division steps and saturating mac).
def MQ : SHReg<0, "mq">;
def SBIT : SHReg<0, "s">;

// SR contains T, M, Q and S.
let Aliases = [T, MQ, SBIT] in
def SR : SHReg<0, "sr">, DwarfRegNum<[22]>;

def GBR : SHReg<0, "gbr">, DwarfRegNum<[18]>;
def VBR : SHReg<0, "vbr">, DwarfRegNum<[19]>;
// The jump table base register of the SH-2A (jsr/n @@(disp,tbr)).
def TBR : SHReg<0, "tbr">;
def SSR : SHReg<0, "ssr">;
def SPC : SHReg<0, "spc">;
def SGR : SHReg<0, "sgr">;
def DBR : SHReg<0, "dbr">;
def MACH : SHReg<0, "mach">, DwarfRegNum<[20]>;
def MACL : SHReg<0, "macl">, DwarfRegNum<[21]>;
def PR : SHReg<0, "pr">, DwarfRegNum<[17]>;
def PC : SHReg<0, "pc">, DwarfRegNum<[16]>;
def FPUL : SHReg<0, "fpul">, DwarfRegNum<[23]>;
def FPSCR : SHReg<0, "fpscr">, DwarfRegNum<[24]>;

//===----------------------------------------------------------------------===//
// Floating-point registers
//===----------------------------------------------------------------------===//

foreach I = 0-15 in {
  def FR#I : SHReg<I, "fr"#I>, DwarfRegNum<[!add(I, 25)]>;
  def XF#I : SHReg<I, "xf"#I>, DwarfRegNum<[!add(I, 87)]>;
}

// The SH-5 has 64 floating-point registers in SHmedia mode.
foreach I = 16-63 in
  def FR#I : SHReg<I, "fr"#I>;

foreach I = [0, 2, 4, 6, 8, 10, 12, 14] in {
  def DR#I : SHRegWithSubRegs<I, "dr"#I,
                              [!cast<Register>("FR"#I),
                               !cast<Register>("FR"#!add(I, 1))],
                              [sub_fhi, sub_flo]>;
  def XD#I : SHRegWithSubRegs<!add(I, 1), "xd"#I,
                              [!cast<Register>("XF"#I),
                               !cast<Register>("XF"#!add(I, 1))],
                              [sub_fhi, sub_flo]>;
}

foreach I = [0, 4, 8, 12] in
  def FV#I : SHRegWithSubRegs<!srl(I, 2), "fv"#I,
                              [!cast<Register>("FR"#I),
                               !cast<Register>("FR"#!add(I, 1)),
                               !cast<Register>("FR"#!add(I, 2)),
                               !cast<Register>("FR"#!add(I, 3))],
                              [sub_fv0, sub_fv1, sub_fv2, sub_fv3]>;

// The SHmedia double registers dr16 to dr62.
foreach I = 8-31 in
  def DR#!mul(I, 2) : SHRegWithSubRegs<!mul(I, 2), "dr"#!mul(I, 2),
                                      [!cast<Register>("FR"#!mul(I, 2)),
                                       !cast<Register>("FR"#!add(!mul(I, 2), 1))],
                                      [sub_fhi, sub_flo]>;

// The SHmedia vector registers fv16 to fv60. The encoding is N / 4, as for
// fv0 to fv12.
foreach I = 4-15 in
  def FV#!mul(I, 4) : SHRegWithSubRegs<I, "fv"#!mul(I, 4),
                                      [!cast<Register>("FR"#!mul(I, 4)),
                                       !cast<Register>("FR"#!add(!mul(I, 4), 1)),
                                       !cast<Register>("FR"#!add(!mul(I, 4), 2)),
                                       !cast<Register>("FR"#!add(!mul(I, 4), 3))],
                                      [sub_fv0, sub_fv1, sub_fv2, sub_fv3]>;

// The SHmedia matrix registers mtrx0, mtrx16, mtrx32 and mtrx48. Each is 16
// floating-point registers.
foreach I = 0-3 in
  def MTRX#!mul(I, 16) : SHReg<!mul(I, 16), "mtrx"#!mul(I, 16)> {
    let Aliases = !foreach(J, [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13,
                               14, 15],
                           !cast<Register>("FR"#!add(!mul(I, 16), J)));
  }

// The SHmedia branch target registers.
foreach I = 0-7 in
  def TR#I : SHReg<I, "tr"#I>;

// The SH-DSP registers. The encoding is the number of the register in the
// destination fields of the DSP instructions (movs and the Dz field).
def DSP_A1 : SHReg<5, "a1">;
def DSP_A0 : SHReg<7, "a0">;
def DSP_X0 : SHReg<8, "x0">;
def DSP_X1 : SHReg<9, "x1">;
def DSP_Y0 : SHReg<10, "y0">;
def DSP_Y1 : SHReg<11, "y1">;
def DSP_M0 : SHReg<12, "m0">;
def DSP_A1G : SHReg<13, "a1g">;
def DSP_M1 : SHReg<14, "m1">;
def DSP_A0G : SHReg<15, "a0g">;
// The DSP status register, and the modulo and repeat registers.
def DSR : SHReg<0, "dsr">;
def MOD : SHReg<0, "mod">;
def RS : SHReg<0, "rs">;
def RE : SHReg<0, "re">;

// The matrix register of ftrv is the XF bank.
let Aliases = [XF0, XF1, XF2, XF3, XF4, XF5, XF6, XF7, XF8, XF9, XF10, XF11,
               XF12, XF13, XF14, XF15] in
def XMTRX : SHReg<0, "xmtrx">;

//===----------------------------------------------------------------------===//
// Register classes
//===----------------------------------------------------------------------===//

// The caller-saved registers come first in the allocation order. r15 is the
// stack pointer.
def GPR : RegisterClass<"SH", [i32], 32,
    (add R0, R1, R2, R3, R4, R5, R6, R7, R8, R9, R10, R11, R12, R13, R14,
         R15)>;

// The registers that a pointer can be in, without r0. Some addressing
// modes (@(r0,rn)) take r0 as the index.
def GPRNoR0 : RegisterClass<"SH", [i32], 32, (sub GPR, R0)>;

// r0 alone. Many instructions with an immediate or a displacement use r0.
def R0C : RegisterClass<"SH", [i32], 32, (add R0)>;

def BANKR : RegisterClass<"SH", [i32], 32, (sequence "R%u_BANK", 0, 7)> {
  let isAllocatable = 0;
}

// The DSP registers that movs.w and movs.l move.
def DSPR : RegisterClass<"SH", [i32], 32,
    (add DSP_A0, DSP_A1, DSP_X0, DSP_X1, DSP_Y0, DSP_Y1, DSP_M0, DSP_M1,
         DSP_A0G, DSP_A1G)> {
  let isAllocatable = 0;
}

// The address registers of movs.w and movs.l: r2 to r5. The 2-bit field is
// 0 for r4, 1 for r5, 2 for r2 and 3 for r3.
def MOVSAddr : RegisterClass<"SH", [i32], 32, (add R2, R3, R4, R5)> {
  let isAllocatable = 0;
}

def FPR32 : RegisterClass<"SH", [f32], 32, (sequence "FR%u", 0, 15)>;

// fr0 alone, the first operand of fmac.
def FR0C : RegisterClass<"SH", [f32], 32, (add FR0)>;

def DR64 : RegisterClass<"SH", [f64], 64,
                         (add DR0, DR2, DR4, DR6, DR8, DR10, DR12, DR14)>;

def XD64 : RegisterClass<"SH", [f64], 64,
                         (add XD0, XD2, XD4, XD6, XD8, XD10, XD12, XD14)> {
  let isAllocatable = 0;
}

// The operands of the pair moves.
def DRXD64 : RegisterClass<"SH", [f64], 64, (add DR64, XD64)> {
  let isAllocatable = 0;
}

def FV128 : RegisterClass<"SH", [v4f32], 128, (add FV0, FV4, FV8, FV12)>;

// FPUL moves values between the general and the floating-point registers.
def FPULC : RegisterClass<"SH", [i32, f32], 32, (add FPUL)>;

def MTRXC : RegisterClass<"SH", [i32], 32, (add XMTRX)> {
  let isAllocatable = 0;
}

// The SHmedia register classes. A general register is 64 bits. It holds
// an i64 value, or an i32 value sign-extended to 64 bits (the GCC sh64
// rule). The members are in the order of their numbers, because the
// disassembler finds a register by its number in the class. The allocation
// order (AltOrders) puts the caller-saved registers first. The reserved
// registers (see SuperHRegisterInfo::getReservedRegs) are not allocated.
def SMGPR : RegisterClass<"SH", [i64, i32], 64, (sequence "R%u", 0, 63)> {
  let AltOrders = [(add (sequence "R%u", 0, 9), (sequence "R%u", 19, 23),
                        (sequence "R%u", 36, 43), (sequence "R%u", 60, 62),
                        (sequence "R%u", 28, 35), (sequence "R%u", 44, 59),
                        (sequence "R%u", 10, 14), R18, R15, R16, R17,
                        (sequence "R%u", 24, 27), R63)];
  let AltOrderSelect = [{ return 1; }];
}
// The SHmedia floating-point registers. The members are in the order of
// their numbers (for the disassembler). The allocation order puts the
// caller-saved registers first: fr12 to fr15 and fr36 to fr63 are
// callee-saved (GCC sh64).
def SMFPR : RegisterClass<"SH", [f32], 32, (sequence "FR%u", 0, 63)> {
  let AltOrders = [(add (sequence "FR%u", 0, 11), (sequence "FR%u", 16, 35),
                        (sequence "FR%u", 12, 15),
                        (sequence "FR%u", 36, 63))];
  let AltOrderSelect = [{ return 1; }];
}
def SMDPR : RegisterClass<"SH", [f64], 64, (sequence "DR%u", 0, 62, 2)> {
  let AltOrders = [(add (sequence "DR%u", 0, 10, 2),
                        (sequence "DR%u", 16, 34, 2), DR12, DR14,
                        (sequence "DR%u", 36, 62, 2))];
  let AltOrderSelect = [{ return 1; }];
}
let isAllocatable = 0 in {
def SMFVR : RegisterClass<"SH", [v4f32], 128,
                          (sequence "FV%u", 0, 60, 4)>;
def SMMTRX : RegisterClass<"SH", [i32], 32, (add MTRX0, MTRX16, MTRX32,
                                                 MTRX48)>;
def TRC : RegisterClass<"SH", [i64], 64, (sequence "TR%u", 0, 7)>;
}

def CCR : RegisterClass<"SH", [i32], 32, (add T)> {
  let CopyCost = -1;
  let isAllocatable = 0;
}
