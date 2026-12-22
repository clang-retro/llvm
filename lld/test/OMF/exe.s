# An MZ executable: a base fixup to DGROUP (msg@SEG), a near call, a far
# call to another module, and a stack segment. The far call is to the same
# segment, so --relax (the default) makes it near: NOP, PUSH CS, CALL.

# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj %s -o %t.o
# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj %S/Inputs/lib.s -o %t.lib.o
# RUN: omf-ld -o %t.exe %t.o %t.lib.o --Map=%t.map
# RUN: %python %S/Inputs/mzdump.py %t.exe | FileCheck %s
# RUN: FileCheck %s --check-prefix=MAP < %t.map
# RUN: omf-ld -o %t.norelax.exe %t.o %t.lib.o --no-relax
# RUN: %python %S/Inputs/mzdump.py %t.norelax.exe | FileCheck %s --check-prefix=NORELAX

# The header is 28 bytes and one relocation, padded to a paragraph. The
# image is the code (1Bh bytes), then "hi$" at the start of DGROUP's
# paragraph plus 0Bh. The stack takes no room in the file.
# CHECK:      MZ size=62 header=32 relocs=1 minalloc=16 maxalloc=65535
# CHECK-NEXT: SS:SP=0001:010e CS:IP=0000:0000
# CHECK-NEXT: reloc 0000:0001
# CHECK-NEXT: 00000: b8 01 00 8e d8 ba 0b 00 e8 0a 00 90 0e e8 0a 00
# CHECK-NEXT: 00010: b8 00 4c cd 21 b4 09 cd 21 c3 cb 68 69 24

# NORELAX:      MZ size=78 header=48 relocs=2
# NORELAX:      reloc 0000:0001
# NORELAX-NEXT: reloc 0000:000e
# NORELAX-NEXT: 00000: b8 01 00 8e d8 ba 0b 00 e8 0a 00 9a 1a 00 00 00

# MAP:      Segment                Class          Group          Address         Size
# MAP:      _TEXT                  CODE           AUTO           0000:0000       0000001b
# MAP-NEXT: CONST                  DATA           DGROUP         0001:000b       00000000
# MAP-NEXT: _DATA                  DATA           DGROUP         0001:000b       00000003
# MAP-NEXT: _BSS                   BSS            DGROUP         0001:000e       00000000
# MAP-NEXT: STACK                  STACK          DGROUP         0001:000e       00000100
# MAP:      Module: {{.*}}exe.s.tmp.o
# MAP-NEXT: 0000:0000       _start
# MAP:      Module: {{.*}}exe.s.tmp.lib.o
# MAP-NEXT: 0000:0015       print
# MAP-NEXT: 0000:001a       farfn
# MAP:      Entry point address: 0000:0000
# MAP-NEXT: Stack:               0001:010e
# MAP-NEXT: Memory size:         0000011e (286.)
# MAP-NEXT: File size:           0000003e (62.)
# MAP-NEXT: Relocations:         1

	.text
	.globl	_start
_start:
	movw	$msg@SEG, %ax
	movw	%ax, %ds
	movw	$msg, %dx
	call	print
	lcallw	$farfn@SEG, $farfn
	movw	$0x4c00, %ax
	int	$0x21

	.data
msg:
	.ascii	"hi$"

	.section .stack,"aw",@nobits
	.p2align 1
	.zero	256
