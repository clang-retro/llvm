# Communal variables go in c_common, of class BSS, in DGROUP, after _BSS.
# Two of one name are one variable, of the larger size; a definition
# replaces a communal variable.

# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj %s -o %t.o
# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj --defsym SECOND=1 %s -o %t2.o
# RUN: omf-ld -o %t.exe %t.o %t2.o --Map=%t.map
# RUN: FileCheck %s < %t.map

# CHECK:      _BSS                   BSS            DGROUP         0000:000a       00000001
# CHECK-NEXT: c_common               BSS            DGROUP         0000:000c       00000005
# CHECK-NEXT: STACK                  STACK          DGROUP         0001:0001       00000010
# CHECK:      Module: {{.*}}common.s.tmp.o
# CHECK-NEXT: 0000:0000       _start
# CHECK-NEXT: 0000:000c       big
# CHECK-NEXT: 0000:0010       byte
# CHECK:      Module: {{.*}}common.s.tmp2.o
# CHECK-NEXT: 0000:000a       defined

.ifndef SECOND
	.text
	.globl	_start
_start:
	movw	$big, %ax
	movw	$byte, %ax
	movw	$defined, %ax
	ret
	.comm	big, 2, 2
	.comm	byte, 1, 1
	.comm	defined, 2, 2
	.section .stack,"aw",@nobits
	.zero	16
.else
	.comm	big, 4, 2
	.bss
	.globl	defined
defined:
	.zero	1
.endif
