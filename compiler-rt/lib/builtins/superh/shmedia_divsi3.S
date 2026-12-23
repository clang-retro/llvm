//===-- shmedia_divsi3.S - SH-5 SHmedia 32-bit division -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The 32-bit division routines of the SH-5 in SHmedia mode with no FPU.
// GCC ("-m5-32media-nofpu -mdiv=call") and the SuperH back end call them
// with a special convention, not with the C convention:
//
//   - The dividend is in r4 and the divisor is in r5. The quotient is in
//     r0, sign-extended to 64 bits. The return address is in r18.
//   - __udivsi3 changes only r0, r20, r21, r22, tr0, tr1 and tr2.
//   - __sdivsi3_1 changes only r0, r1, r20, r21 and tr0.
//
// The routines do not change r4 and r5. A division by zero gives an
// unspecified quotient.
//
// The SuperH ELF targets put "_" before each C name, so the symbols are
// ___udivsi3 and ___sdivsi3_1.
//
// Each routine is a restoring division with 32 steps, without branches.
// X holds the partial remainder in the high 32 bits and the bits of the
// dividend and the quotient in the low 32 bits. D is the divisor, shifted
// left by 32. One step shifts X left by one bit; if X >= D, it subtracts D
// from X and sets bit 0 of X (a quotient bit).
//
//===----------------------------------------------------------------------===//

#ifdef __SHMEDIA__

	.mode	SHmedia
	.section .text..SHmedia32, "ax"

// One step of __udivsi3. X is in r0, D is in r20. The unsigned divisor can
// be 2^31 or more, so the shift can move a bit out of X. Then the true X is
// more than D, and the step subtracts.
	.macro	UDIV_STEP
	shlri	r0, 63, r21		// r21 = the bit that the shift moves out
	add	r0, r0, r0
	cmpgtu	r20, r0, r22		// r22 = D > X
	cmpgtu	r22, r21, r22		// r22 = 1: no subtraction
	sub	r0, r20, r21
	addi	r21, 1, r21
	cmveq	r22, r21, r0		// if r22 = 0: X = X - D + 1
	.endm

// One step of __sdivsi3_1. The magnitudes are 2^31 or less, so the shift
// cannot move a bit out of X.
	.macro	SDIV_STEP
	add	r0, r0, r0
	cmpgtu	r20, r0, r1		// r1 = D > X: no subtraction
	sub	r0, r20, r21
	addi	r21, 1, r21
	cmveq	r1, r21, r0		// if r1 = 0: X = X - D + 1
	.endm

/// unsigned __udivsi3(unsigned a (r4), unsigned b (r5)): returns a / b in r0.
	.balign	8
	.global	___udivsi3
	.type	___udivsi3, @function
___udivsi3:
	addz.l	r4, r63, r0		// X = a
	addz.l	r5, r63, r20
	shlli	r20, 32, r20		// D = b << 32
	.rept	32
	UDIV_STEP
	.endr
	add.l	r0, r63, r0		// the quotient, sign-extended
	ptabs	r18, tr0
	blink	tr0, r63
	.size	___udivsi3, . - ___udivsi3

/// int __sdivsi3_1(int a (r4), int b (r5)): returns a / b in r0, rounded
/// toward zero.
	.balign	8
	.global	___sdivsi3_1
	.type	___sdivsi3_1, @function
___sdivsi3_1:
	add.l	r4, r63, r0		// X = |a|
	sub	r63, r0, r21
	cmpgt	r63, r0, r1
	cmvne	r1, r21, r0
	add.l	r5, r63, r20		// D = |b| << 32
	sub	r63, r20, r21
	cmpgt	r63, r20, r1
	cmvne	r1, r21, r20
	shlli	r20, 32, r20
	.rept	32
	SDIV_STEP
	.endr
	add.l	r0, r63, r0		// the quotient, sign-extended
	xor	r4, r5, r1		// bit 31 = 1: the signs are different
	shlli	r1, 32, r1
	sub	r63, r0, r21
	cmpgt	r63, r1, r1
	cmvne	r1, r21, r0		// the signs are different: negate
	add.l	r0, r63, r0
	ptabs	r18, tr0
	blink	tr0, r63
	.size	___sdivsi3_1, . - ___sdivsi3_1

#endif // __SHMEDIA__
