//===-- modsi3.S - 32-bit signed remainder for 16-bit x86 -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// si_int __modsi3(si_int a, si_int b): a % b. The remainder has the sign of
// a, as in C.
//
//===----------------------------------------------------------------------===//

#include "asm.h"

FUNCTION(___modsi3)
	pushw	%bp
	movw	%sp, %bp
	pushw	%si
	movw	ARG(0), %ax
	movw	ARG(1), %dx
	movw	ARG(2), %bx
	movw	ARG(3), %cx
	movw	%dx, %si	// sign bit of SI: sign of the remainder
	testw	%dx, %dx
	jns	1f
	NEG32(%dx, %ax)
1:	testw	%cx, %cx
	jns	2f
	NEG32(%cx, %bx)
2:	CALL(___i8086_udivmodsi)
	movw	%bx, %ax
	movw	%cx, %dx
	testw	%si, %si
	jns	3f
	NEG32(%dx, %ax)
3:	popw	%si
	popw	%bp
	RET
