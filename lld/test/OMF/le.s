# An LE program for a DOS extender, from an i386 ELF object: code and
# read-only data in object 1, data, BSS and the stack in object 2. Each
# absolute address is a 32-bit offset fixup, so that the extender can load
# the objects anywhere; a call in object 1 needs none.

# RUN: llvm-mc -triple=i386-pc-msdos -filetype=obj %s -o %t.o
# RUN: rm -rf %t.dir && mkdir %t.dir && cd %t.dir
# RUN: omf-ld --format=le --stack=4096 -o le.exe %t.o
# RUN: %python %S/Inputs/lxdump.py le.exe --data | FileCheck %s

# The stack follows the data and BSS (Ch + 20h bytes, at 10h): ESP is its
# top.
# CHECK:      LE stub=128 cpu=2 os=1 flags=00000200
# CHECK-NEXT: pages=2 pagesize=4096 lastpage=12
# CHECK-NEXT: EIP=1:0 ESP=2:1030 autodata=2 heap=0x0
# CHECK-NEXT: objects=2 imports=0 preload=0 resources=0
# CHECK-NEXT: object 1: size=0x19 base=0x10000 pages=1 read exec big
# CHECK-NEXT:   page 1: file=0x1b4 size=0x19 flags=0
# CHECK-NEXT:     offset32 at 001 -> obj 1:16
# CHECK-NEXT:     offset32 at 006 -> obj 2:0
# CHECK-NEXT:     offset32 at 010 -> obj 2:8
# CHECK-NEXT:     0000: ba 16 00 01 00 a1 00 00 02 00 e8 06 00 00 00 b9
# CHECK-NEXT:     0010: 08 00 02 00 c3 c3 68 69 00
# CHECK-NEXT: object 2: size=0x1030 base=0x20000 pages=1 read write big
# CHECK-NEXT:   page 2: file=0x11b4 size=0xc flags=0
# CHECK-NEXT:     offset32 at 000 -> obj 1:16
# CHECK-NEXT:     offset32 at 004 -> obj 1:15
# CHECK-NEXT:     0000: 16 00 01 00 15 00 01 00 00 00 00 00
# CHECK-NEXT: resident 0: le

# NE options that LE output does not have are errors.
# RUN: not omf-ld --format=le -o %t.exe %t.o --protmode --term-instance 2>&1 \
# RUN:   | FileCheck %s --check-prefix=ERR
# ERR-DAG: error: --protmode needs --format=windows or --format=os2
# ERR-DAG: error: --term-instance needs --format=lx

	.text
	.globl	_start
_start:
	movl	$msg, %edx
	movl	ptr, %eax
	call	func
	movl	$table, %ecx
	ret
func:
	ret

	.section .rodata
msg:
	.asciz	"hi"

	.data
	.p2align 2
ptr:
	.long	msg
	.long	func
table:
	.long	0

	.bss
	.zero	32

	.section .stack,"aw",@nobits
	.p2align 4
	.zero	16
