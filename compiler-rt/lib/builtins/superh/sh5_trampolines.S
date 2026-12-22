//===-- sh5_trampolines.S - SH-5 SHcompact call trampolines --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The SHcompact call trampolines of the SH-5 32-bit ABI. SHcompact code can
// only see the low 32 bits of a register, but the SH-5 ABI passes a 64-bit
// value (a long long, a double without an FPU register, a part of a
// structure) in one 64-bit register. SHcompact code calls these SHmedia
// routines to move such values between memory and the full registers.
//
// The routines have the names and the interface that the GCC sh64 compiler
// uses, so that objects from GCC and from clang can use them. The C names
// get the prefix "_" on the SuperH, so the symbols start with "___". This file is
// our own implementation of that interface; docs/superh-codegen.md gives it.
//
// The call cookie describes each argument register r2-r9. A 3-bit field
// (r2-r5) or a 4-bit field (r6-r9) holds:
//   0     the register is ready;
//   1     load the register from the stack (pop 8 bytes);
//   2     the register holds an address: put the address + 8 in the next
//         register, then load the register from the address;
//   3     the register holds an address: load the register from it;
//   4+k   copy the register from dr(2k) (unprototyped calls only).
// Bits 1-3 give N: after the fields, load the last N argument registers
// from the stack. Bit 0 asks for the return trampoline. The field of rn
// starts at bit 29, 26, 23, 20, 16, 12, 8 or 4 for r2 to r9.
//
// SHmedia maps the SHcompact PR to r18 and MACH:MACL to r17. The routines
// use only r19-r25 and tr0-tr3, which the SH-5 ABI lets a callee change,
// and the registers that the interface names.
//
//===----------------------------------------------------------------------===//

	.mode	SHmedia
	.section .text..SHmedia32,"ax"
	.align	2

// Copy the double register dr(2 * r21) to r22. The link register is r25.
// Each table entry is 16 bytes.
sh5_get_dr:
	pta	1f, tr3
	gettr	tr3, r23
	shlli	r21, 4, r24
	add	r23, r24, r23
	ptabs	r23, tr3
	blink	tr3, r63
	.balign	16
1:
	.irp	n, 0, 2, 4, 6, 8, 10
	fmov.dq	dr\n, r22
	ptabs	r25, tr3
	blink	tr3, r63
	nop
	.endr

// Process the field of one argument register for the call trampoline.
// reg: the register. next: the next argument register (r63 for r9).
// shift, mask: the place of the field in the cookie (r20).
.macro	CALL_REG reg, next, shift, mask
	shlri	r20, \shift, r21
	andi	r21, \mask, r21
	pta	9f, tr1
	beqi	r21, 0, tr1
	pta	8f, tr2
	bnei	r21, 1, tr2
	// 1: pop the register from the stack.
	ld.q	r15, 0, \reg
	addi	r15, 8, r15
	blink	tr1, r63
8:	movi	4, r22
	pta	7f, tr2
	bge	r21, r22, tr2
	// 2 or 3: load the register from its address.
	pta	6f, tr2
	beqi	r21, 3, tr2
	addi	\reg, 8, \next
6:	ld.q	\reg, 0, \reg
	blink	tr1, r63
	// 4 or more: copy the register from a double register.
7:	addi	r21, -4, r21
	pta	sh5_get_dr, tr2
	blink	tr2, r25
	or	r22, r63, \reg
9:
.endm

// Call the function at r0 with the cookie in r1. The arguments are in
// r2-r9, the FPU registers and the stack. With bit 0 of the cookie, the
// trampoline keeps the return address in r10 and splits the 64-bit result
// in r2 into r2 and r3 (the high word in r2 on a big-endian CPU).
	.global	___GCC_shcompact_call_trampoline
	.type	___GCC_shcompact_call_trampoline, @function
___GCC_shcompact_call_trampoline:
	or	r1, r63, r20
	CALL_REG r2, r3, 29, 7
	CALL_REG r3, r4, 26, 7
	CALL_REG r4, r5, 23, 7
	CALL_REG r5, r6, 20, 7
	CALL_REG r6, r7, 16, 15
	CALL_REG r7, r8, 12, 15
	CALL_REG r8, r9, 8, 15
	CALL_REG r9, r63, 4, 15
	// Pop the last N argument registers: jump into the pop sequence.
	shlri	r20, 1, r21
	andi	r21, 7, r21
	movi	8, r22
	sub	r22, r21, r22
	shlli	r22, 3, r22
	pta	1f, tr1
	gettr	tr1, r23
	add	r23, r22, r23
	ptabs	r23, tr1
	blink	tr1, r63
1:
	.irp	n, 2, 3, 4, 5, 6, 7, 8, 9
	ld.q	r15, 0, r\n
	addi	r15, 8, r15
	.endr
	ptabs	r0, tr0
	andi	r20, 1, r21
	pta	2f, tr1
	bnei	r21, 0, tr1
	blink	tr0, r63
2:	or	r18, r63, r10
	blink	tr0, r18
#ifdef __LITTLE_ENDIAN__
	shari	r2, 32, r3
	add.l	r2, r63, r2
#else
	add.l	r2, r63, r3
	shari	r2, 32, r2
#endif
	ptabs	r10, tr0
	blink	tr0, r63
	.size	___GCC_shcompact_call_trampoline, . - ___GCC_shcompact_call_trampoline

// Process the field of one argument register for the incoming-argument
// routine. reg: the register. shift, mask: the place of the field in the
// cookie (r20). r21 is the next free place in the save area. With pass 1,
// store a register with field 2 or 3; r23 is 1 inside a group of registers
// that holds one value. With pass 2, store a register with field 1.
.macro	INCOMING_REG pass, reg, shift, mask
	shlri	r20, \shift, r22
	andi	r22, \mask, r22
	pta	9f, tr1
.if \pass == 1
	beqi	r22, 0, tr1
	beqi	r22, 1, tr1
	movi	4, r24
	bge	r22, r24, tr1
	st.q	r21, 0, \reg
	// The first register of a group gets the address.
	pta	7f, tr2
	bnei	r23, 0, tr2
	or	r21, r63, \reg
7:	movi	0, r23
	pta	8f, tr2
	bnei	r22, 2, tr2
	movi	1, r23
.else
	bnei	r22, 1, tr1
	st.q	r21, 0, \reg
.endif
8:	addi	r21, 8, r21
9:
.endm

// Store the argument registers that the cookie in MACH names in the save
// area at MACL. First come the groups of registers with fields 2, ..., 2, 3
// (each one holds one value): the first register of a group gets the
// address of the group. Then come the registers with field 1, then the last
// N registers. Thus these registers are just below the stack arguments, as
// if the caller had pushed them. Each register takes 8 bytes. The routine
// changes only r0, MACH, MACL and PR.
	.global	___GCC_shcompact_incoming_args
	.type	___GCC_shcompact_incoming_args, @function
___GCC_shcompact_incoming_args:
	shlri	r17, 32, r20
	add.l	r17, r63, r21
	movi	0, r23
	.irp	pass, 1, 2
	INCOMING_REG \pass, r2, 29, 7
	INCOMING_REG \pass, r3, 26, 7
	INCOMING_REG \pass, r4, 23, 7
	INCOMING_REG \pass, r5, 20, 7
	INCOMING_REG \pass, r6, 16, 15
	INCOMING_REG \pass, r7, 12, 15
	INCOMING_REG \pass, r8, 8, 15
	INCOMING_REG \pass, r9, 4, 15
	.endr
	// Store the last N argument registers: jump into the store sequence.
	shlri	r20, 1, r22
	andi	r22, 7, r22
	movi	8, r24
	sub	r24, r22, r24
	shlli	r24, 3, r24
	pta	1f, tr1
	gettr	tr1, r23
	add	r23, r24, r23
	ptabs	r23, tr1
	blink	tr1, r63
1:
	.irp	n, 2, 3, 4, 5, 6, 7, 8, 9
	st.q	r21, 0, r\n
	addi	r21, 8, r21
	.endr
	ptabs	r18, tr0
	blink	tr0, r63
	.size	___GCC_shcompact_incoming_args, . - ___GCC_shcompact_incoming_args

// Return a 64-bit result from an SHcompact function: join r2 and r3 into
// r2 (the high word is r2 on a big-endian CPU) and return to PR.
	.global	___GCC_shcompact_return_trampoline
	.type	___GCC_shcompact_return_trampoline, @function
___GCC_shcompact_return_trampoline:
#ifdef __LITTLE_ENDIAN__
	shlli	r2, 32, r19
	shlri	r19, 32, r19
	shlli	r3, 32, r2
#else
	shlli	r3, 32, r19
	shlri	r19, 32, r19
	shlli	r2, 32, r2
#endif
	or	r2, r19, r2
	ptabs	r18, tr0
	blink	tr0, r63
	.size	___GCC_shcompact_return_trampoline, . - ___GCC_shcompact_return_trampoline
