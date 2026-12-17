! RUN: llvm-mc -triple=sh4el-unknown-elf -filetype=obj %s -o %t.o
! RUN: llvm-objdump -s -j .data %t.o | FileCheck %s

! In GNU as for SuperH, ".word" is 16 bits and ".align N" aligns to 2**N
! bytes.

	.data
	.byte	1
	.align	1
	.word	0x0203
	.align	2
	.long	0x04050607
	.uaword	0x0809
	.ualong	0x0a0b0c0d
	.short	0x0e0f
! CHECK: 0000 01000302 07060504 09080d0c 0b0a0f0e
