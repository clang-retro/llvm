//===-- AlphaRegisterInfo.td - Alpha registers -------------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The Alpha has 32 integer registers and 32 floating-point registers. All are
// 64 bits wide. Register 31 of each file always reads as zero.
//
// The assembly name of an integer register is its software name from the
// Alpha calling standard (v0, t0, ..., zero). The assembler also accepts
// "$N" and "rN".
//
//===----------------------------------------------------------------------===//

/// An Alpha integer register.
class AlphaGPR<bits<5> num, string n> : Register<n> {
  let HWEncoding{4-0} = num;
  let Namespace = "Alpha";
  let DwarfNumbers = [!cast<int>(num)];
}

/// An Alpha floating-point register.
class AlphaFPR<bits<5> num, string n> : Register<n> {
  let HWEncoding{4-0} = num;
  let Namespace = "Alpha";
  let DwarfNumbers = [!add(32, !cast<int>(num))];
}

def R0  : AlphaGPR< 0, "v0">;
def R1  : AlphaGPR< 1, "t0">;
def R2  : AlphaGPR< 2, "t1">;
def R3  : AlphaGPR< 3, "t2">;
def R4  : AlphaGPR< 4, "t3">;
def R5  : AlphaGPR< 5, "t4">;
def R6  : AlphaGPR< 6, "t5">;
def R7  : AlphaGPR< 7, "t6">;
def R8  : AlphaGPR< 8, "t7">;
def R9  : AlphaGPR< 9, "s0">;
def R10 : AlphaGPR<10, "s1">;
def R11 : AlphaGPR<11, "s2">;
def R12 : AlphaGPR<12, "s3">;
def R13 : AlphaGPR<13, "s4">;
def R14 : AlphaGPR<14, "s5">;
def R15 : AlphaGPR<15, "fp">;
def R16 : AlphaGPR<16, "a0">;
def R17 : AlphaGPR<17, "a1">;
def R18 : AlphaGPR<18, "a2">;
def R19 : AlphaGPR<19, "a3">;
def R20 : AlphaGPR<20, "a4">;
def R21 : AlphaGPR<21, "a5">;
def R22 : AlphaGPR<22, "t8">;
def R23 : AlphaGPR<23, "t9">;
def R24 : AlphaGPR<24, "t10">;
def R25 : AlphaGPR<25, "t11">;
def R26 : AlphaGPR<26, "ra">;
def R27 : AlphaGPR<27, "t12">;
def R28 : AlphaGPR<28, "at">;
def R29 : AlphaGPR<29, "gp">;
def R30 : AlphaGPR<30, "sp">;
def R31 : AlphaGPR<31, "zero">;

foreach i = 0...31 in
  def F#i : AlphaFPR<i, "f"#i>;

/// The integer registers. An i32 value is always held sign-extended to 64
/// bits, as the Alpha calling standard requires.
def GPRC : RegisterClass<"Alpha", [i64, i32], 64, (sequence "R%u", 0, 31)>;

/// The floating-point registers. LDS converts an f32 value to the register
/// format, so f32 and f64 share the registers.
def F8RC : RegisterClass<"Alpha", [f64, f32], 64, (sequence "F%u", 0, 31)>;
