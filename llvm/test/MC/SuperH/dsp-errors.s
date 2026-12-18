! RUN: not llvm-mc -triple=sheb-unknown-elf -mcpu=sh-dsp %s -o /dev/null 2>&1 \
! RUN:   | FileCheck %s
! RUN: not llvm-mc -triple=sheb-unknown-elf -mcpu=sh4al-dsp %s -o /dev/null \
! RUN:   2>&1 | FileCheck --check-prefix=SH4AL %s
! RUN: not llvm-mc -triple=sheb-unknown-elf -mcpu=sh4 %s -o /dev/null 2>&1 \
! RUN:   | FileCheck --check-prefix=SH4 %s

! The SH-DSP instructions that are not valid, and the SH4AL-DSP forms on the
! SH-DSP. The messages agree with GNU as where GNU as gives one.

! CHECK: [[@LINE+3]]:2: error: this move needs the SH4AL-DSP
! SH4AL-NOT: :[[@LINE+2]]:{{.*}}error
! SH4: [[@LINE+1]]:2: error: invalid instruction
	movx.l @r4,x0
! CHECK: [[@LINE+2]]:2: error: this operation needs the SH4AL-DSP
! SH4AL-NOT: :[[@LINE+1]]:{{.*}}error
	psub y0,x0,a0
! CHECK: [[@LINE+2]]:2: error: invalid movx address register
! SH4AL: [[@LINE+1]]:2: error: invalid movx address register
	movx.w @r6,x0
! CHECK: [[@LINE+2]]:2: error: invalid movy address register
! SH4AL: [[@LINE+1]]:2: error: invalid movy address register
	movy.w @r4,y0
! CHECK: [[@LINE+1]]:2: error: condition not followed by conditionalizable insn
	dct pshl #1,a0
! CHECK: [[@LINE+1]]:2: error: condition not followed by conditionalizable insn
	dct
! CHECK: [[@LINE+1]]:2: error: multiple condition specifications
	dct dcf padd x0,y0,a0
! CHECK: [[@LINE+1]]:2: error: bad combined pmuls output operand
	padd x0,y0,m0 pmuls x0,y0,m0
! CHECK: [[@LINE+1]]:2: error: insn cannot be combined with pmuls
	pand x0,y0,a0 pmuls x0,y0,m0
! CHECK: [[@LINE+1]]:2: error: insn cannot be combined with pmuls
	dct padd x0,y0,a0 pmuls x0,y0,m0
! CHECK: [[@LINE+1]]:2: error: multiple parallel processing specifications
	padd x0,y0,a0 psub x0,y0,a0
! CHECK: [[@LINE+1]]:2: error: multiple movx specifications
	movx.w @r4,x0 movx.w @r5,x1
! CHECK: [[@LINE+1]]:2: error: multiple movy specifications
	nopy movy.w @r6,y0
! CHECK: [[@LINE+1]]:2: error: the index register of movx must be r8
	movx.w @r4+r9,x0
! CHECK: [[@LINE+1]]:2: error: the index register of movy must be r9
	movy.w @r6+r8,y0
! CHECK: [[@LINE+1]]:2: error: invalid operands for padd
	padd y0,x0,a0
! CHECK: [[@LINE+1]]:2: error: invalid operands for pclr
	pclr mach
! CHECK: [[@LINE+1]]:2: error: the shift count must be from -64 to 127
	pshl #200,a0
! CHECK: [[@LINE+1]]:16: error: unrecognized characters at end of parallel processing insn
	movx.w @r4,x0 bogus
! CHECK: [[@LINE+1]]:10: error: invalid operand for instruction
	movs.w @r6,x0
! SH4AL: [[@LINE+1]]:2: error: insn cannot be combined with non-nopy
	movx.l @r4,x0 movy.w @r6,y0
! SH4AL: [[@LINE+1]]:2: error: insn cannot be combined with non-nopx
	movy.l @r2,y0 movx.w @r4,x0
! SH4AL: [[@LINE+1]]:2: error: bad combined pmuls output operand
	pclr y1 pmuls x0,y0,m0

! Without the DSP, the DSP register names are labels and the DSP
! instructions are not known.
! SH4: [[@LINE+1]]:2: error: invalid instruction
	padd x0,y0,a0
! SH4: [[@LINE+1]]:9: error: invalid operand for instruction
	lds r1,dsr
! CHECK: [[@LINE+1]]:2: error: instruction requires: fpu
	lds r1,fpscr
