# A 16-bit Windows program (NE): imports by ordinal and by name from a
# directive file and from --import, a segment fixup to DGROUP, a far call
# to a code segment of another module, and a far pointer in the data.

# RUN: llvm-mc -triple=i8086-pc-win16 -filetype=obj %s -o %t.o
# RUN: llvm-mc -triple=i8086-pc-win16 -target-abi=large -filetype=obj %S/Inputs/far.s -o %t.far.o
# RUN: rm -rf %t.dir && mkdir %t.dir && cd %t.dir
# RUN: echo '# Imports' > imp.lnk
# RUN: echo 'import MessageBox USER.1' >> imp.lnk
# RUN: echo 'import ExitProcess KERNEL.ExitProc # by name' >> imp.lnk
# RUN: omf-ld --format=windows -o p.exe %t.o %t.far.o @imp.lnk \
# RUN:   --import=GetVersion=KERNEL.3 --heap=1024 --stack=4096 --Map=p.map
# RUN: %python %S/Inputs/nedump.py p.exe --data | FileCheck %s
# RUN: FileCheck %s --check-prefix=MAP < p.map

# The code segments are packed in one NE segment, so the far call to farfn
# is relaxed to NOP, PUSH CS, CALL. The data segment is DGROUP: the stack
# of --stack follows the 18h bytes of data and BSS.
# CHECK:      stub=128 linker=5.1
# CHECK-NEXT: flags=0202 autodata=2 heap=0x400 stack=0x1000
# CHECK-NEXT: CS:IP=1:0000 SS:SP=2:0000
# CHECK-NEXT: segments=2 modules=2 movable=0 align=1 resources=0
# CHECK-NEXT: os=2 other=00 expver=3.00
# CHECK-NEXT: segment 1: file=0xfa size=0x1c min=0x1c relocs dpl3
# CHECK-NEXT:   0000: b8 ff ff 8e d8 ba 00 00 9a ff ff 00 00 9a ff ff
# CHECK-NEXT:   0010: 00 00 90 0e e8 04 00 b8 ff ff cb cb
# CHECK-NEXT:   reloc segment at 0001 -> seg 2:0000
# CHECK-NEXT:   reloc far at 0009 -> import 1.1
# CHECK-NEXT:   reloc far at 000e -> import 2.ExitProc
# CHECK-NEXT:   reloc offset at 0018 -> import 2.3
# CHECK-NEXT: segment 2: file=0x138 size=0x8 min=0x18 data preload relocs dpl3
# CHECK-NEXT:   0000: 68 69 00 00 1b 00 ff ff
# CHECK-NEXT:   reloc segment at 0006 -> seg 1:001b
# CHECK-NEXT: resident 0: p
# CHECK-NEXT: nonresident 0: p.exe
# CHECK-NEXT: module 1: USER
# CHECK-NEXT: module 2: KERNEL

# The map shows the NE segment numbers in place of frames.
# MAP:      _TEXT                  CODE           AUTO           0001:0000       0000001b
# MAP-NEXT: noname_TEXT            CODE           AUTO           0001:001b       00000001
# MAP-NEXT: CONST                  DATA           DGROUP         0002:0000       00000000
# MAP-NEXT: _DATA                  DATA           DGROUP         0002:0000       00000008
# MAP-NEXT: _BSS                   BSS            DGROUP         0002:0008       00000010
# MAP-NEXT: STACK                  STACK          DGROUP         0002:0018       00001000
# MAP:      0001:0000       _start
# MAP:      0001:001b       farfn
# MAP:      Entry point address: 0001:0000
# MAP-NEXT: Stack:               0002:1018
# MAP:      Relocations:         5

	.text
	.globl	_start
_start:
	movw	$msg@SEG, %ax
	movw	%ax, %ds
	movw	$msg, %dx
	lcallw	$MessageBox@SEG, $MessageBox
	lcallw	$ExitProcess@SEG, $ExitProcess
	lcallw	$farfn@SEG, $farfn
	movw	$GetVersion, %ax
	lretw

	.data
msg:
	.asciz	"hi"
	.p2align 1
ptr:
	.short	farfn
	.short	farfn@SEG

	.bss
	.zero	16

	.section .stack,"aw",@nobits
	.p2align 1
	.zero	512
