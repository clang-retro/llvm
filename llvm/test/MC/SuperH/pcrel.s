! RUN: llvm-mc -triple=sh4el-unknown-elf -mcpu=sh4 -filetype=obj %s -o %t.o
! RUN: llvm-objdump -d --no-show-raw-insn %t.o | FileCheck %s

! The PC-relative forms with labels and with @(disp,pc). mov.l and mova
! use (PC & ~3) + 4 as the base, so the field depends on the address of the
! instruction. The expected targets are the GNU as 2.42 targets.

	.text
start:
! CHECK:      0: mov.l 0x8,r1
	mov.l	.Lc,r1
! CHECK-NEXT: 2: mov.l 0x8,r2
	mov.l	.Lc,r2
! CHECK-NEXT: 4: mova 0x8,r0
	mova	.Lc,r0
! CHECK-NEXT: 6: mov.w 0xc,r3
	mov.w	.Lw,r3
.Lc:	.long	0x12345678

.Lw:	.word	0x1234
! CHECK:      e: mov.l 0x18,r4
	mov.l	@(10,pc),r4
! CHECK-NEXT: 10: mov.w 0x18,r5
	mov.w	@(8,pc),r5
! CHECK-NEXT: 12: bt 0x0 <start>
	bt	start
! CHECK-NEXT: 14: bf.s 0x16 <start+0x16>
	bf/s	.+2
! CHECK-NEXT: 16: bra 0x0 <start>
	bra	start
	nop
	.align	2
	.long	0
	.skip	4060
! CHECK:      ffc: bra 0x0 <start>
	bra	start
	nop
