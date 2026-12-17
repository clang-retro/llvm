! RUN: not llvm-mc -triple=sh4el-unknown-elf -mcpu=sh4 %s 2>&1 | FileCheck %s
! RUN: not llvm-mc -triple=sh4el-unknown-elf -mcpu=sh1 %s 2>&1 \
! RUN:   | FileCheck --check-prefix=SH1 %s

! CHECK: :[[@LINE+1]]:7: error: the immediate must be from -128 to 255
	mov	#256,r1
! CHECK: :[[@LINE+1]]:7: error: the immediate must be from -128 to 255
	and	#-129,r0
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: invalid operand for instruction
	and	#1,r1
! The 12-bit displacement form is an SH-2A instruction.
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: instruction requires: sh2a
	mov.l	@(64,r1),r2
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: the displacement is out of range or is not a multiple of the access size
	mov.w	@(3,r1),r0
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: instruction requires: sh2a
	mov.b	@(1,r1),r2
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: invalid operand for instruction
	fadd	dr1,dr2
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: expected a register after '@-'
	mov.l	r1,@-4
! CHECK: :[[@LINE+1]]:2: error: instruction requires: sh4a
	movli.l	@r1,r0

! SH1: :[[@LINE+1]]:2: error: instruction requires: sh2
	mul.l	r1,r2
! SH1: :[[@LINE+1]]:2: error: instruction requires: fpu
	fadd	fr1,fr2
! SH1: :[[@LINE+1]]:2: error: instruction requires: dyn-shift
	shad	r1,r2
