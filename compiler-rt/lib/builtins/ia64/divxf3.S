//===-- divxf3.S - 80-bit long double division for IA-64 ------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// long double __divxf3(long double a, long double b)
//
// IA-64 has no divide instruction. frcpa gives an approximation y0 of 1/b
// with about 8.8 good bits, or the IEEE result for the special cases (a zero,
// infinite or NaN operand), with p6 clear. Newton-Raphson steps in status
// field 1 (wide exponent range, 64-bit precision, no traps) refine y and the
// quotient q. The last step q + r*y, with the exact remainder r = a - b*q,
// rounds in status field 0, so the result follows the rounding mode and sets
// the flags of the program.
//
// Arguments are in f8 and f9; the result is in f8.
//
//===----------------------------------------------------------------------===//

        .text
        .align  32
        .global __divxf3#
        .type   __divxf3#, @function
        .proc   __divxf3#
__divxf3:
        frcpa.s0        f6, p6 = f8, f9         // y0 ~ 1/b
        ;;
(p6)    fnma.s1         f7 = f9, f6, f1         // e0 = 1 - b*y0
        ;;
(p6)    fma.s1          f6 = f6, f7, f6         // y1 = y0 + y0*e0
(p6)    fma.s1          f7 = f7, f7, f0         // e1 = e0*e0
        ;;
(p6)    fma.s1          f6 = f6, f7, f6         // y2 = y1 + y1*e1
(p6)    fma.s1          f7 = f7, f7, f0         // e2 = e1*e1
        ;;
(p6)    fma.s1          f6 = f6, f7, f6         // y3 = y2 + y2*e2
        ;;
(p6)    fnma.s1         f7 = f9, f6, f1         // e3 = 1 - b*y3
(p6)    fma.s1          f10 = f8, f6, f0        // q0 = a*y3
        ;;
(p6)    fma.s1          f6 = f6, f7, f6         // y4 = y3 + y3*e3
(p6)    fnma.s1         f11 = f9, f10, f8       // r0 = a - b*q0
        ;;
(p6)    fma.s1          f10 = f11, f6, f10      // q1 = q0 + r0*y4
        ;;
(p6)    fnma.s1         f11 = f9, f10, f8       // r1 = a - b*q1
        ;;
(p6)    fma.s0          f8 = f11, f6, f10       // q = q1 + r1*y4, rounded
(p6)    br.ret.sptk.many b0
        ;;
        mov             f8 = f6                 // special case from frcpa
        br.ret.sptk.many b0
        .endp   __divxf3#
        .size   __divxf3#, . - __divxf3#

        .section .note.GNU-stack, "", @progbits
