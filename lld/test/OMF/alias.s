# --alias and the alias directive: a name that no object defines stands for
# another symbol, as with the Watcom linkers' alias directive.

# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj %s -o %t.o
# RUN: not omf-ld -o %t.exe %t.o 2>&1 | FileCheck %s --check-prefix=UNDEF
# UNDEF: error: undefined symbol: vfprintf

# RUN: omf-ld -o %t.exe %t.o --alias=vfprintf=small_vfprintf --Map=%t.map
# RUN: %python %S/Inputs/mzdump.py %t.exe | FileCheck %s
# CHECK: CS:IP=0000:0000
# RUN: echo 'alias vfprintf = small_vfprintf' > %t.lnk
# RUN: omf-ld -o %t2.exe %t.o @%t.lnk
# RUN: cmp %t.exe %t2.exe

# An object's definition wins over the alias.
# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj --defsym DEFINE=1 %s -o %t.def.o
# RUN: omf-ld -o %t3.exe %t.def.o --alias=vfprintf=small_vfprintf --Map=%t3.map
# RUN: FileCheck %s --check-prefix=DEF < %t3.map
# DEF: 0000:0005 {{ *}}vfprintf

# RUN: not omf-ld -o %t.exe %t.o --alias=vfprintf 2>&1 | FileCheck %s --check-prefix=BAD
# BAD: error: --alias: expected NAME=TARGET: vfprintf

	.text
	.globl	_start
_start:
	call	vfprintf
	ret
	.globl	small_vfprintf
small_vfprintf:
	ret
.ifdef DEFINE
	.globl	vfprintf
vfprintf:
	ret
.endif
