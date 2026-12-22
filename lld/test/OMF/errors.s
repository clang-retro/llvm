# Diagnostics.

# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj %s -o %t.o
# RUN: not omf-ld -o %t.exe %t.o 2>&1 | FileCheck %s --check-prefix=UNDEF
# UNDEF: error: undefined symbol: missing
# UNDEF-NEXT: >>> referenced by {{.*}}errors.s.tmp.o

# RUN: not omf-ld -o %t.exe %t.o --format=elf 2>&1 \
# RUN:   | FileCheck %s --check-prefix=FORMAT
# FORMAT: error: unknown --format value: elf (expected exe, com, windows, os2, le, lx or vxd)

# RUN: not omf-ld -o %t.exe %s 2>&1 | FileCheck %s --check-prefix=TYPE
# TYPE: error: {{.*}}errors.s: unknown file type; the OMF linker takes OMF objects and archives of them

# RUN: not omf-ld 2>&1 | FileCheck %s --check-prefix=NOINPUT
# NOINPUT: error: no input files

# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj --defsym NOSTART=1 %s -o %t.nostart.o
# RUN: not omf-ld -o %t.exe %t.nostart.o 2>&1 | FileCheck %s --check-prefix=NOSTART
# NOSTART: error: no start address: link the startup code first, or use --entry
# RUN: omf-ld -o %t.entry.exe %t.nostart.o --entry=second
# RUN: %python %S/Inputs/mzdump.py %t.entry.exe | FileCheck %s --check-prefix=ENTRY
# ENTRY: CS:IP=0000:0001
# RUN: not omf-ld -o %t.exe %t.nostart.o --entry=nothere 2>&1 \
# RUN:   | FileCheck %s --check-prefix=NOENTRY
# NOENTRY: error: undefined symbol: nothere

# RUN: omf-ld --version | FileCheck %s --check-prefix=VERSION
# RUN: lld -flavor omf --version | FileCheck %s --check-prefix=VERSION
# VERSION: LLD {{.*}} (compatible with DOS linkers)

.ifndef NOSTART
	.text
	.globl	_start
_start:
	call	missing
	ret
.else
	.text
	ret
	.globl	second
second:
	ret
.endif
	.section .stack,"aw",@nobits
	.zero	16
