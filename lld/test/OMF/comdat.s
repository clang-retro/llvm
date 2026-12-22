# COMDATs: the linker keeps the first copy of a "pick any" COMDAT (inl), a
# strong definition replaces a weak one (weakfn), and --gc-sections removes
# the COMDATs and code segments that nothing uses.

# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj %s -o %t.o
# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj %S/Inputs/comdat2.s -o %t2.o
# RUN: omf-ld -o %t.exe %t.o %t2.o --Map=%t.map
# RUN: %python %S/Inputs/mzdump.py %t.exe | FileCheck %s --check-prefix=ALL
# RUN: omf-ld -o %t.gc.exe %t.o %t2.o --gc-sections --print-gc-sections \
# RUN:   --Map=%t.gc.map | FileCheck %s --check-prefix=GC-PRINT
# RUN: %python %S/Inputs/mzdump.py %t.gc.exe | FileCheck %s --check-prefix=GC
# RUN: FileCheck %s --check-prefix=GC-MAP < %t.gc.map

# Without --gc-sections: _start, inl (first copy), keep, dead, then the
# _TEXT of the second object with weakfn. The second inl and the weak
# weakfn are dropped.
# ALL:      00000: e8 0b 00 e8 0b 00 e8 0b 00 b8 00 4c cd 21 b0 01
# ALL-NEXT: 00010: c3 c3 90 c3 b0 04 c3

# GC-PRINT: removing unused COMDAT {{.*}}.o:COMDAT dead
# GC-PRINT-NOT: removing

# GC:      00000: e8 0b 00 e8 0b 00 e8 09 00 b8 00 4c cd 21 b0 01
# GC-NEXT: 00010: c3 c3 b0 04 c3

# GC-MAP:      Module: {{.*}}comdat.s.tmp.o
# GC-MAP-NEXT: 0000:0000       _start
# GC-MAP-NEXT: 0000:000e       inl
# GC-MAP-NEXT: 0000:0011       keep
# GC-MAP-NEXT: Module: {{.*}}comdat.s.tmp2.o
# GC-MAP-NEXT: 0000:0012       weakfn

# Two strong definitions of a name are an error, unless
# --allow-multiple-definition keeps the first. The segments of the second
# object stay in the program; only a COMDAT can be dropped.
# RUN: not omf-ld -o %t.dup.exe %t.o %t.o 2>&1 | FileCheck %s --check-prefix=DUP
# DUP: error: duplicate symbol: _start
# DUP-NEXT: >>> defined in {{.*}}comdat.s.tmp.o
# DUP-NEXT: >>> defined in {{.*}}comdat.s.tmp.o
# DUP: error: duplicate symbol: keep
# RUN: omf-ld -o %t.dup.exe %t.o %t.o %t2.o --allow-multiple-definition
# RUN: %python %S/Inputs/mzdump.py %t.dup.exe | FileCheck %s --check-prefix=MULTI
# MULTI:      00000: e8 0b 00 e8 0b 00 e8 19 00 b8 00 4c cd 21 b0 01
# MULTI-NEXT: 00010: c3 c3 90 c3 e8 f7 ff e8 f7 ff e8 05 00 b8 00 4c

	.text
	.globl	_start
_start:
	call	inl
	call	keep
	call	weakfn
	movw	$0x4c00, %ax
	int	$0x21

	.section .text.inl,"axG",@progbits,inl,comdat
	.globl	inl
inl:
	movb	$1, %al
	ret

	.section .text.keep,"ax",@progbits
	.globl	keep
keep:
	ret

	.section .text.dead,"ax",@progbits
	.globl	dead
dead:
	nop
	ret

	.section .text.weakfn,"ax",@progbits
	.weak	weakfn
weakfn:
	movb	$3, %al
	ret

	.section .stack,"aw",@nobits
	.zero	16
