//===-- SuperHCallingConv.td - SuperH calling conventions --*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SuperH calling convention of GCC (not the Renesas
// convention). The C++ function CC_SuperH in SuperHISelLowering.cpp assigns
// the arguments, because the GCC rules for the floating-point registers do
// not fit the TableGen rules. This file gives the return values and the
// callee-saved registers.
//
//===----------------------------------------------------------------------===//

/// Match if the subtarget function F returns true.
class CCIfSubtarget<string F, CCAction A>
    : CCIf<!strconcat("State.getMachineFunction().getSubtarget<SuperHSubtarget>().", F), A>;

// Return values: r0 to r3 for integers, fr0 and fr1 (dr0 and dr2) for
// floating point when the FPU has the type. GCC uses r2 and r3 only for
// 16-byte values that are not BLKmode, for example _Complex double without
// a double FPU and _Complex long long.
def RetCC_SuperH : CallingConv<[
  CCIfType<[i1, i8, i16], CCPromoteToType<i32>>,
  CCIfType<[f32], CCIfSubtarget<"hasFPRegs()", CCAssignToReg<[FR0, FR1]>>>,
  CCIfType<[f64], CCIfSubtarget<"hasDoubleRegs()", CCAssignToReg<[DR0, DR2]>>>,
  CCIfType<[f32], CCBitConvertToType<i32>>,
  CCIfType<[i32], CCAssignToReg<[R0, R1, R2, R3]>>
]>;

// Windows CE return values: r0 for integers up to 32 bits, fr0 or dr0 for
// floating point when the FPU has the type. Larger values are returned in
// memory: the caller gives the address as the first argument.
def RetCC_SuperH_WinCE : CallingConv<[
  CCIfType<[i1, i8, i16], CCPromoteToType<i32>>,
  CCIfType<[f32], CCIfSubtarget<"hasFPRegs()", CCAssignToReg<[FR0]>>>,
  CCIfType<[f64], CCIfSubtarget<"hasDoubleRegs()", CCAssignToReg<[DR0]>>>,
  CCIfType<[f32], CCBitConvertToType<i32>>,
  CCIfType<[i32], CCAssignToReg<[R0]>>
]>;

// SH-5 return values (GCC sh64, 32-bit ABI): r2 for integers, fr0 or dr0
// for floating point. A 64-bit integer is in the 64-bit r2. SHcompact code
// sees it as r2 and r3 (the high word in r2 on a big-endian CPU), and the
// SHcompact trampolines move it between the two forms.
def RetCC_SuperH_SH5 : CallingConv<[
  CCIfType<[i1, i8, i16], CCPromoteToType<i32>>,
  CCIfType<[f32], CCIfSubtarget<"hasFPRegs()", CCAssignToReg<[FR0]>>>,
  CCIfType<[f64], CCIfSubtarget<"hasDoubleRegs()", CCAssignToReg<[DR0]>>>,
  CCIfType<[f32], CCBitConvertToType<i32>>,
  CCIfType<[i32], CCAssignToReg<[R2, R3]>>
]>;

// SHmedia return values (GCC sh64, -m5-32media): r2 for integers up to 64
// bits, fr0 for a float and dr0 for a double. An i32 value is
// sign-extended to 64 bits.
def RetCC_SuperH_SHmedia : CallingConv<[
  CCIfType<[i1, i8, i16], CCPromoteToType<i32>>,
  CCIfType<[i32, i64], CCAssignToReg<[R2]>>,
  CCIfType<[f32], CCAssignToReg<[FR0]>>,
  CCIfType<[f64], CCAssignToReg<[DR0]>>
]>;

// The callee-saved registers: r8-r14 and fr12-fr15. PR is not callee-saved
// in the ABI, but each function that makes a call must save its own return
// address, so it is in the list.
def CSR_SuperH : CalleeSavedRegs<(add PR, R14, R13, R12, R11, R10, R9, R8)>;
def CSR_SuperH_FPU : CalleeSavedRegs<(add CSR_SuperH, FR15, FR14, FR13,
                                          FR12)>;

// The SH-5 callee-saved registers in SHcompact mode: r10-r14 and
// fr12-fr15. r8 and r9 are argument registers.
def CSR_SuperH_SH5 : CalleeSavedRegs<(add PR, R14, R13, R12, R11, R10)>;
def CSR_SuperH_SH5_FPU : CalleeSavedRegs<(add CSR_SuperH_SH5, FR15, FR14,
                                              FR13, FR12)>;
// The registers that a call through the SHcompact call trampoline with a
// 64-bit result keeps: the trampoline keeps the return address in r10.
def CSR_SuperH_SH5_RT : CalleeSavedRegs<(sub CSR_SuperH_SH5, R10)>;
def CSR_SuperH_SH5_FPU_RT : CalleeSavedRegs<(sub CSR_SuperH_SH5_FPU, R10)>;

// The SHmedia callee-saved registers: r10-r14, r28-r35, r44-r59, fr12-fr15
// and fr36-fr63 (as double pairs). r18
// holds the return address: each function that makes a call saves it.
// GCC keeps only the low 32 bits of r10-r14 at a call, so a call keeps only
// r28-r35, r44-r59 and the floating-point registers
// (CSR_SuperH_SHmedia_Call). The prologue saves all 64 bits of each
// register.
def CSR_SuperH_SHmedia_Call
    : CalleeSavedRegs<(add (sequence "R%u", 28, 35),
                           (sequence "R%u", 44, 59), DR12, DR14,
                           (sequence "DR%u", 36, 62, 2))>;
def CSR_SuperH_SHmedia
    : CalleeSavedRegs<(add R18, R14, R13, R12, R11, R10,
                           CSR_SuperH_SHmedia_Call)>;

// The interrupt handlers save all the registers that they change.
def CSR_SuperH_Interrupt : CalleeSavedRegs<(add CSR_SuperH, R7, R6, R5, R4,
                                                R3, R2, R1, R0, MACH, MACL)>;
def CSR_SuperH_Interrupt_FPU
    : CalleeSavedRegs<(add CSR_SuperH_Interrupt, FPUL,
                           (sequence "FR%u", 15, 0))>;
