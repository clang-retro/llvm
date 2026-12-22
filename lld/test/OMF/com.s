# A .COM program (tiny model): code and data in DGROUP, loaded at 100h. The
# file starts at the code, after the PSP, and BSS at the end takes no room.

# RUN: llvm-mc -triple=i8086-pc-msdos --target-abi=tiny -filetype=obj %s -o %t.o
# RUN: omf-ld --format=com -o %t.com %t.o
# RUN: %python %S/Inputs/mzdump.py %t.com | FileCheck %s

# CHECK:      COM size=16
# CHECK-NEXT: 00100: ba 0d 01 b4 09 cd 21 bb 10 01 ff 07 c3 68 69 24

# A segment fixup cannot be in a .COM program.
# RUN: llvm-mc -triple=i8086-pc-msdos --target-abi=tiny -filetype=obj \
# RUN:   --defsym SEG=1 %s -o %t.seg.o
# RUN: not omf-ld --format=com -o %t.seg.com %t.seg.o 2>&1 \
# RUN:   | FileCheck %s --check-prefix=SEG
# SEG: error: a .COM program cannot have segment relocations: there are 1; the first is at 0000:010e

# The first 256 bytes are the PSP.
# RUN: llvm-mc -triple=i8086-pc-msdos --target-abi=tiny -filetype=obj \
# RUN:   --defsym PSP=1 %s -o %t.psp.o
# RUN: not omf-ld --format=com -o %t.psp.com %t.psp.o 2>&1 \
# RUN:   | FileCheck %s --check-prefix=PSP
# PSP: error: the start address of a .COM program must be 0000:0100, not 0000:0000
# PSP: error: a .COM program has data in its first 256 bytes

	.text
.ifndef PSP
	.org	0x100
.endif
	.globl	_start
_start:
	movw	$msg, %dx
	movb	$9, %ah
	int	$0x21
	movw	$counter, %bx
	incw	(%bx)
	ret
.ifdef SEG
	movw	$_start@SEG, %ax
.endif

	.data
msg:
	.ascii	"hi$"

	.bss
counter:
	.zero	2
