# Two code segments (the medium model's ra_TEXT and rb_TEXT) share a frame,
# as in the "AUTO" groups of the Watcom linkers, so --relax (the default)
# makes the far call and jump between them near, with no MZ relocation.

# RUN: llvm-mc -triple=i8086-pc-msdos --target-abi=medium -filetype=obj %s -o %t.a.o
# RUN: llvm-mc -triple=i8086-pc-msdos --target-abi=medium -filetype=obj \
# RUN:   --defsym B=1 %s -o %t.b.o
# RUN: omf-ld -o %t.exe %t.a.o %t.b.o --Map=%t.map
# RUN: %python %S/Inputs/mzdump.py %t.exe | FileCheck %s
# RUN: FileCheck %s --check-prefix=MAP < %t.map
# RUN: omf-ld -o %t.norelax.exe %t.a.o %t.b.o --no-relax
# RUN: %python %S/Inputs/mzdump.py %t.norelax.exe | FileCheck %s --check-prefix=NORELAX

# CHECK:      relocs=0
# CHECK:      00000: 90 0e e8 05 00 e9 02 00 89 c0 cb

# MAP:      ra_TEXT                CODE           AUTO           0000:0000       0000000a
# MAP-NEXT: rb_TEXT                CODE           AUTO           0000:000a       00000001

# NORELAX:      relocs=2
# NORELAX:      reloc 0000:0003
# NORELAX-NEXT: reloc 0000:0008
# NORELAX-NEXT: 00000: 9a 0a 00 00 00 ea 0a 00 00 00 cb

.ifndef B
	.file	"ra.c"
	.text
	.globl	_start
_start:
	lcallw	$farfn@SEG, $farfn
	ljmpw	$farfn@SEG, $farfn
	.section .stack,"aw",@nobits
	.zero	16
.else
	.file	"rb.c"
	.text
	.globl	farfn
farfn:
	lretw
.endif
