//===-- AlphaCallingConv.td - Alpha calling conventions ----*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The calling convention of Windows NT on Alpha, from the Alpha calling
// standard. The first six arguments go in registers. Argument N uses a0+N if
// it is an integer and f16+N if it is a floating-point value, so each
// register shadows the register with the same number in the other file. The
// other arguments go on the stack in 8-byte slots. A 32-bit integer is
// sign-extended to 64 bits, also when it is unsigned.
//
//===----------------------------------------------------------------------===//

/// The arguments.
def CC_Alpha : CallingConv<[
  CCIfType<[i32], CCPromoteToType<i64>>,
  CCIfType<[i64],
           CCAssignToRegWithShadow<[R16, R17, R18, R19, R20, R21],
                                   [F16, F17, F18, F19, F20, F21]>>,
  CCIfType<[f32, f64],
           CCAssignToRegWithShadow<[F16, F17, F18, F19, F20, F21],
                                   [R16, R17, R18, R19, R20, R21]>>,
  CCIfType<[i64, f32, f64], CCAssignToStack<8, 8>>
]>;

/// The return values: v0 for an integer, f0 and f1 for floating-point
/// values.
def RetCC_Alpha : CallingConv<[
  CCIfType<[i32], CCPromoteToType<i64>>,
  CCIfType<[i64], CCAssignToReg<[R0]>>,
  CCIfType<[f32, f64], CCAssignToReg<[F0, F1]>>
]>;

/// The registers that a function must keep: s0 to s5, fp, ra and f2 to f9.
/// The prologue saves ra with them, because a call changes it.
def CSR_Alpha : CalleeSavedRegs<(add R26, R9, R10, R11, R12, R13, R14, R15,
                                     F2, F3, F4, F5, F6, F7, F8, F9)>;
