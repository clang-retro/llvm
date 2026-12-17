! RUN: not llvm-mc -triple=sh4el-unknown-elf -mcpu=sh4 -filetype=obj %s \
! RUN:   -o /dev/null 2>&1 | FileCheck %s

	.text
start:
! A branch target in another section or undefined is an error, as in GNU as.
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: the PC-relative target must be a label in the same section
	bsr	ext
	nop
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: the PC-relative target is out of range or is not aligned
	bt	far
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: the PC-relative target is out of range or is not aligned
	mov.w	.Lodd,r1
	.byte	0
.Lodd:	.byte	0
	.skip	300
far:
	nop
