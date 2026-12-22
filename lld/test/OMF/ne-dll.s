# A 16-bit Windows DLL: an export from the object (EXPDEF), exports from
# --export with an ordinal, an internal name, and a private one. The
# segments of a DLL are moveable, so a segment fixup to code goes through a
# moveable entry. A DLL needs no start address.

# RUN: llvm-mc -triple=i8086-pc-win16 -filetype=obj %s -o %t.o
# RUN: rm -rf %t.dir && mkdir %t.dir && cd %t.dir
# RUN: omf-ld --format=windows --dll -o MYDLL.DLL %t.o \
# RUN:   --export=BAR.5=bar_impl,resident --export=HIDDEN,private \
# RUN:   --description='My DLL'
# RUN: %python %S/Inputs/nedump.py MYDLL.DLL --data | FileCheck %s

# FOO has no ordinal: it gets the lowest one that is free after HIDDEN took
# the first, and its name is resident. HIDDEN has no name.
# CHECK:      flags=8201 autodata=2 heap=0x0 stack=0x0
# CHECK-NEXT: CS:IP=0:0000 SS:SP=0:0000
# CHECK-NEXT: segments=2 modules=0 movable=3 align=1 resources=0
# CHECK-NEXT: os=2 other=00 expver=3.00
# CHECK-NEXT: segment 1: file=0x10a size=0x4 min=0x4 moveable shared dpl3
# CHECK-NEXT:   0000: cb cb cb cb
# CHECK-NEXT: segment 2: file=0x10e size=0x4 min=0x4 data moveable shared preload relocs dpl3
# CHECK-NEXT:   0000: 03 00 ff ff
# CHECK-NEXT:   reloc segment at 0002 -> entry 2
# CHECK-NEXT: entry 1: moveable 1:0002 flags=03
# CHECK-NEXT: entry 2: moveable 1:0000 flags=03
# CHECK-NEXT: entry 5: moveable 1:0001 flags=03
# CHECK-NEXT: resident 0: MYDLL
# CHECK-NEXT: resident 2: FOO
# CHECK-NEXT: resident 5: BAR
# CHECK-NEXT: nonresident 0: My DLL

	.text
	.globl	FOO
FOO:
	lretw
	.globl	bar_impl
bar_impl:
	lretw
	.globl	HIDDEN
HIDDEN:
	lretw
internal:
	lretw

	.data
	.globl	table
table:
	.short	internal
	.short	internal@SEG

	.section	.omf.exports,"",@progbits
	.asciz	"FOO"
