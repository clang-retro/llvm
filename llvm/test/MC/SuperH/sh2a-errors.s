! RUN: not llvm-mc -triple=sheb-unknown-elf -mcpu=sh2a %s 2>&1 \
! RUN:   | FileCheck %s
! RUN: not llvm-mc -triple=sheb-unknown-elf -mcpu=sh4 %s 2>&1 \
! RUN:   | FileCheck --check-prefix=SH4 %s
! RUN: not llvm-mc -triple=sheb-unknown-elf -mcpu=sh2a-nofpu %s 2>&1 \
! RUN:   | FileCheck --check-prefix=NOFPU %s

! The operand ranges of the SH-2A instructions, and the instructions that
! other CPUs do not have.

! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: the immediate must be from -524288 to 524287
	movi20	#524288,r1
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: the immediate must be a multiple of 256 from -134217728 to 134217472
	movi20s	#257,r1
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: the bit number must be from 0 to 7
	bset	#8,r1
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: the displacement is out of range or is not a multiple of the access size
	mov.l	r1,@(16384,r2)
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: the displacement is out of range or is not a multiple of the access size
	mov.w	@(3,r1),r2
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: the displacement is out of range or is not a multiple of the access size
	jsr/n	@@(1024,tbr)
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: expected '(' after '@@'
	jsr/n	@@r1

! The SH-4 FPU instructions that the SH-2A FPU does not have.
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: instruction requires: fpu-double,sh4
	fipr	fv0,fv4
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: instruction requires: fpu-double,sh4
	frchg

! SH4: :[[@LINE+1]]:{{[0-9]+}}: error: instruction requires: sh2a
	movi20	#1,r1
! SH4: :[[@LINE+1]]:{{[0-9]+}}: error: instruction requires: sh2a
	divs	r0,r1
! SH4: :[[@LINE+1]]:{{[0-9]+}}: error: instruction requires: sh2a
	rts/n
! SH4: :[[@LINE+2]]:{{[0-9]+}}: error: instruction requires: fpu,sh2a
! NOFPU: :[[@LINE+1]]:{{[0-9]+}}: error: instruction requires: fpu,sh2a
	fmov.s	fr1,@(4,r2)
! NOFPU: :[[@LINE+1]]:{{[0-9]+}}: error: instruction requires: fpu,dyn-shift
	fsqrt	fr1
