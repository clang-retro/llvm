//===-- udivmod.S - 32-bit unsigned division for 16-bit x86 ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// __i8086_udivmodsi divides DX:AX by CX:BX. It returns the quotient in DX:AX
// and the remainder in CX:BX, and keeps SI, DI and BP. It is not a C function:
// the division helpers call it with the operands in registers.
//
// A divisor of less than 65536 takes two DIV instructions. A larger divisor
// gives a quotient of less than 65536, so 16 steps of shift and subtract are
// enough. Division by zero causes the divide-error interrupt, as DIV does.
//
//===----------------------------------------------------------------------===//

#include "asm.h"

FUNCTION(___i8086_udivmodsi)
	testw	%cx, %cx
	jnz	.Llarge
	// Divisor in BX: high word first, then the low word with the remainder.
	pushw	%ax
	movw	%dx, %ax
	xorw	%dx, %dx
	divw	%bx
	movw	%ax, %cx	// high word of the quotient
	popw	%ax
	divw	%bx
	movw	%dx, %bx	// remainder
	movw	%cx, %dx
	xorw	%cx, %cx
	RET

.Llarge:
	// The quotient fits in AX. The partial remainder is DI:SI and starts
	// as the high word of the dividend, which is less than the divisor.
	pushw	%si
	pushw	%di
	movw	%dx, %si
	xorw	%di, %di
	movw	$16, %dx
.Lstep:
	shlw	%ax		// next dividend bit into the remainder;
	rclw	%si		// AX also collects the quotient bits
	rclw	%di
	jc	.Lsub		// a 33-bit remainder is larger than the divisor
	cmpw	%cx, %di
	jb	.Lnext
	ja	.Lsub
	cmpw	%bx, %si
	jb	.Lnext
.Lsub:
	subw	%bx, %si
	sbbw	%cx, %di
	incw	%ax
.Lnext:
	decw	%dx
	jnz	.Lstep
	movw	%si, %bx
	movw	%di, %cx
	xorw	%dx, %dx
	popw	%di
	popw	%si
	RET
