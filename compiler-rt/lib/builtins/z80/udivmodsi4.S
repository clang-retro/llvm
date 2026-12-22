//===-- udivmodsi4.S - 32-bit unsigned division ---------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// su_int __udivmodsi4(su_int a, su_int b, su_int *rem): a / b, and a % b in
// *rem when rem is not null. For the Z80 and the 8080: only 8080
// instructions. a comes in DE:HL (HL is the low word), b and rem on the
// stack; the quotient goes in DE:HL. BC is kept; A and the flags are not.
// The SM83 uses udivmodsi4.c.
//
// The dividend N and the remainder R are 8 bytes on the stack, N first, so
// one rotate through the 8 bytes moves the next bit of N into R. N collects
// the quotient bits. Leading zero bytes of the dividend are skipped.
//
// The frame, from SP: N (4 bytes), R (4), the caller's BC (2), the return
// address (2), b (4), rem (2).
//
//===----------------------------------------------------------------------===//

#ifndef __sm83__

#define N 0
#define R 4
#define B 12
#define REM 16

	.text
	.globl	__udivmodsi4
__udivmodsi4:
	push	bc
	ld	bc, 0
	push	bc		// R = 0
	push	bc
	push	de		// N = a
	push	hl
	ld	c, 32		// C: steps left

	// Skip the leading zero bytes of N, while more than 8 steps are left.
1:	ld	hl, N + 3
	add	hl, sp
	ld	a, (hl)
	or	a
	jp	nz, 2f
	ld	a, c
	cp	9
	jp	c, 2f
	sub	8
	ld	c, a
	ld	b, 3		// N3 = N2, N2 = N1, N1 = N0, N0 = 0
3:	dec	hl
	ld	a, (hl)
	inc	hl
	ld	(hl), a
	dec	hl
	dec	b
	jp	nz, 3b
	ld	(hl), 0
	jp	1b

	// One step: rotate R:N left by one bit.
2:	ld	hl, N
	add	hl, sp
	and	a		// carry = 0
	ld	a, (hl)
	rla
	ld	(hl), a
	inc	hl
	ld	a, (hl)
	rla
	ld	(hl), a
	inc	hl
	ld	a, (hl)
	rla
	ld	(hl), a
	inc	hl
	ld	a, (hl)
	rla
	ld	(hl), a
	inc	hl
	ld	a, (hl)
	rla
	ld	(hl), a
	inc	hl
	ld	a, (hl)
	rla
	ld	(hl), a
	inc	hl
	ld	a, (hl)
	rla
	ld	(hl), a
	inc	hl
	ld	a, (hl)
	rla
	ld	(hl), a		// HL: R3

	// Compare R with b from the top byte: no subtraction if R < b.
	ld	de, B + 3 - (R + 3)
	add	hl, de		// HL: b3
	ex	de, hl		// DE: b3
	ld	hl, R + 3
	add	hl, sp		// HL: R3
	ld	b, 4
4:	ld	a, (de)
	cp	(hl)		// b - R: carry when R > b
	jp	c, 5f
	jp	nz, 7f		// R < b
	dec	hl
	dec	de
	dec	b
	jp	nz, 4b		// R = b: subtract

	// R = R - b, low byte first, and set the quotient bit.
5:	ld	hl, B
	add	hl, sp
	ex	de, hl		// DE: b0
	ld	hl, R
	add	hl, sp		// HL: R0
	ld	a, (de)
	ld	b, a
	ld	a, (hl)
	sub	b
	ld	(hl), a
	inc	hl
	inc	de
	ld	a, (de)
	ld	b, a
	ld	a, (hl)
	sbc	a, b
	ld	(hl), a
	inc	hl
	inc	de
	ld	a, (de)
	ld	b, a
	ld	a, (hl)
	sbc	a, b
	ld	(hl), a
	inc	hl
	inc	de
	ld	a, (de)
	ld	b, a
	ld	a, (hl)
	sbc	a, b
	ld	(hl), a
	ld	hl, N
	add	hl, sp
	inc	(hl)		// quotient bit 0 = 1 (it is 0 after the rotate)

7:	dec	c
	jp	nz, 2b

	// Store R in *rem, then return N.
	ld	hl, REM
	add	hl, sp
	ld	e, (hl)
	inc	hl
	ld	d, (hl)
	ld	a, d
	or	e
	jp	z, 8f
	ld	hl, R
	add	hl, sp
	ld	b, 4
9:	ld	a, (hl)
	ld	(de), a
	inc	hl
	inc	de
	dec	b
	jp	nz, 9b
8:	pop	hl		// quotient
	pop	de
	pop	bc		// drop R
	pop	bc
	pop	bc		// the caller's BC
	ret

#endif
