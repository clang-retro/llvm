//===-- udivsi3.S - 32-bit division for the 68000 -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// __udivsi3, __umodsi3, __divsi3 and __modsi3 for CPUs before the 68020,
// which only divide 32 bits by 16 bits (DIVU). The four functions share one
// core and are in this file, so that the core is called with a short BSR in
// all programs. umodsi3.S, divsi3.S and modsi3.S are empty: they only stop
// the generic C files from being built.
//
// A division by zero causes the processor's divide-by-zero exception.
//
//===----------------------------------------------------------------------===//

#include "asm.h"

// The LLVM assembler takes only some 68000 forms: CMPI, not CMP, for an
// immediate; MOVE.W Dn,Dn in place of TST.W; a size on BSR.

// udivmod: unsigned 32-bit division.
//   In:  D0 = a, D1 = b.
//   Out: D0 = a / b, D1 = a % b.
//   Changes D2, A0 and A1.
	.text
	.p2align 1
udivmod:
	cmpi.l #0x10000, %d1
	bcc 2f

	// b < 65536: divide the high word, then the remainder and the low word.
	move.l %d0, %d2
	clr.w %d2
	swap %d2		// D2 = high word of a
	divu %d1, %d2		// D2 = remainder : high word of the quotient
	move.l %d2, %a0
	move.w %d0, %d2		// D2 = remainder : low word of a
	divu %d1, %d2		// D2 = remainder : low word of the quotient
	move.l %a0, %d0
	swap %d0
	move.w %d2, %d0		// D0 = quotient
	clr.w %d2
	swap %d2
	move.l %d2, %d1		// D1 = remainder
	rts

	// b >= 65536, so the quotient fits in 16 bits. Shift a and b right until
	// b fits in 16 bits and divide: the result q is the quotient or the
	// quotient + 1. Only the low word of D0 holds q until the end.
2:	move.l %d0, %a0		// A0 = a
	move.l %d1, %a1		// A1 = b
3:	lsr.l #1, %d1
	lsr.l #1, %d0
	cmpi.l #0x10000, %d1
	bcc 3b
	divu %d1, %d0

	// Remainder a - q * b. If q * b is more than a, decrease q and try again.
4:	move.l %a1, %d2
	mulu %d0, %d2		// q * low word of b
	move.l %a1, %d1
	swap %d1
	mulu %d0, %d1		// q * high word of b
	swap %d1
	move.w %d1, %d1
	bne 5f			// q * b >= 2^32
	clr.w %d1
	add.l %d1, %d2		// D2 = q * b
	bcs 5f
	move.l %a0, %d1
	sub.l %d2, %d1		// D1 = a - q * b
	bcc 6f
5:	sub.w #1, %d0
	bra 4b
6:	and.l #0xffff, %d0
	rts

// The arguments are at 8(%sp) and 12(%sp) after D2 is saved.
#define A (8,%sp)
#define B (12,%sp)

	FUNCTION SYM(__udivsi3)
	move.l %d2, -(%sp)
	move.l A, %d0
	move.l B, %d1
	bsr.w udivmod
	move.l (%sp)+, %d2
	rts
	END SYM(__udivsi3)

	FUNCTION SYM(__umodsi3)
	move.l %d2, -(%sp)
	move.l A, %d0
	move.l B, %d1
	bsr.w udivmod
	move.l %d1, %d0
	move.l (%sp)+, %d2
	rts
	END SYM(__umodsi3)

// sdivmod: divide the absolute values of the arguments.
	.p2align 1
sdivmod:
	move.l (12,%sp), %d0	// a, past one more return address
	bpl 1f
	neg.l %d0
1:	move.l (16,%sp), %d1	// b
	bpl 2f
	neg.l %d1
2:	bra udivmod

	FUNCTION SYM(__divsi3)
	move.l %d2, -(%sp)
	bsr.w sdivmod
	move.l A, %d1
	move.l B, %d2
	eor.l %d2, %d1
	bpl 1f			// the signs are the same
	neg.l %d0
1:	move.l (%sp)+, %d2
	rts
	END SYM(__divsi3)

	FUNCTION SYM(__modsi3)
	move.l %d2, -(%sp)
	bsr.w sdivmod
	move.l %d1, %d0
	move.l A, %d2
	bpl 1f			// the remainder has the sign of a
	neg.l %d0
1:	move.l (%sp)+, %d2
	rts
	END SYM(__modsi3)

	NOEXECSTACK
