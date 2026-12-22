# --stack makes the stack segment at least that large; SS:SP is its end.

# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj %s -o %t.o
# RUN: omf-ld -o %t.exe %t.o
# RUN: %python %S/Inputs/mzdump.py %t.exe | FileCheck %s --check-prefix=DEFAULT
# RUN: omf-ld -o %t.big.exe %t.o --stack=0x2000
# RUN: %python %S/Inputs/mzdump.py %t.big.exe | FileCheck %s --check-prefix=BIG
# RUN: not omf-ld -o %t.bad.exe %t.o --stack=0x20000 2>&1 \
# RUN:   | FileCheck %s --check-prefix=BAD

# DEFAULT: MZ size=34 header=32 relocs=0 minalloc=16 maxalloc=65535
# DEFAULT: SS:SP=0000:0102
# BIG: MZ size=34 header=32 relocs=0 minalloc=512 maxalloc=65535
# BIG: SS:SP=0000:2002
# BAD: error: invalid --stack value: 0x20000

	.text
	.globl	_start
_start:
	ret
	.p2align 1
	.section .stack,"aw",@nobits
	.zero	256
