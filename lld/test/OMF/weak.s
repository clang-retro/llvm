# An undefined weak symbol resolves to its default (WKEXT), __omf_weak_null,
# and does not load an archive member. The startup code defines the default
# at offset 0 of _TEXT.

# RUN: rm -rf %t && mkdir %t
# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj --defsym START=1 %s -o %t/start.o
# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj %s -o %t/main.o
# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj --defsym LIB=1 %s -o %t/lib.o
# RUN: llvm-ar rcs %t/lib.a %t/lib.o
# RUN: omf-ld -o %t/out.exe %t/start.o %t/main.o %t/lib.a --Map=%t/out.map
# RUN: FileCheck %s < %t/out.map
# RUN: %python %S/Inputs/mzdump.py %t/out.exe | FileCheck %s --check-prefix=CODE

# CHECK:      Module: {{.*}}start.o
# CHECK-NEXT: 0000:0000       __omf_weak_null
# CHECK:      Module: {{.*}}main.o
# CHECK-NEXT: 0000:0001       _start
# CHECK-NOT:  maybe

# The call goes to offset 0.
# CODE: 00000: c3 e8 fc ff c3

# With the member on the command line, the symbol is defined.
# RUN: omf-ld -o %t/out2.exe %t/start.o %t/main.o %t/lib.o
# RUN: %python %S/Inputs/mzdump.py %t/out2.exe | FileCheck %s --check-prefix=DEF
# DEF: 00000: c3 e8 01 00 c3 c3

.ifdef START
	.text
	.globl	__omf_weak_null
__omf_weak_null:
	ret
	.section .stack,"aw",@nobits
	.zero	16
.else
.ifdef LIB
	.text
	.globl	maybe
maybe:
	ret
.else
	.text
	.globl	_start
_start:
	call	maybe
	ret
	.weak	maybe
.endif
.endif
