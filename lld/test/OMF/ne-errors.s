# Diagnostics of NE output.

# RUN: llvm-mc -triple=i8086-pc-win16 -filetype=obj %s -o %t.o
# RUN: llvm-mc -triple=i8086-pc-win16 -target-abi=large -filetype=obj --defsym BIG=1 %s -o %t.big.o
# RUN: llvm-mc -triple=i8086-pc-win16 -filetype=obj %S/Inputs/nedll.s -o %t.dll.o

# NE options need an NE format.
# RUN: not omf-ld --dll -o %t.exe %t.dll.o 2>&1 | FileCheck %s --check-prefix=DOS
# RUN: not omf-ld -o %t.exe %t.o %t.big.o --import=farfn=KERNEL.1 2>&1 \
# RUN:   | FileCheck %s --check-prefix=DOSIMPORT
# DOS:       error: --dll needs --format=windows or --format=os2
# DOSIMPORT: error: --import= needs --format=windows or --format=os2

# RUN: not omf-ld --format=windows --dll -o %t.dll %t.dll.o \
# RUN:   --segment-flags=code:bogus --alignment=3 2>&1 \
# RUN:   | FileCheck %s --check-prefix=OPTIONS
# OPTIONS-DAG: error: --alignment must be a power of 2
# OPTIONS-DAG: error: unknown segment attribute in --segment-flags: bogus

# RUN: not omf-ld --format=windows --dll -o %t.dll %t.dll.o --import=BAD \
# RUN:   2>&1 | FileCheck %s --check-prefix=IMPORT
# IMPORT: error: invalid --import=BAD (expected <symbol>=<module>[.<ordinal>|.<name>])

# RUN: not omf-ld --format=windows --dll -o %t.dll %t.dll.o --export=NOPE \
# RUN:   2>&1 | FileCheck %s --check-prefix=EXPORT
# EXPORT: error: cannot export NOPE: NOPE is not defined

# RUN: echo 'format windows' > %t.lnk
# RUN: echo 'option frobnicate' >> %t.lnk
# RUN: echo 'import' >> %t.lnk
# RUN: not omf-ld --dll -o %t.dll %t.dll.o @%t.lnk 2>&1 \
# RUN:   | FileCheck %s --check-prefix=DIRECTIVE
# DIRECTIVE: warning: option directive: ignoring unsupported option frobnicate
# DIRECTIVE: error: import directive: expected a name and a module

# farfn is in another NE segment, so a near call cannot reach it.
# RUN: not omf-ld --format=windows -o %t.exe %t.o %t.big.o 2>&1 \
# RUN:   | FileCheck %s --check-prefix=NEAR
# NEAR: error: {{.*}}ne-errors.s.tmp.o:_TEXT+0x1 (to farfn): a self-relative fixup to another segment is not possible in an NE file

.ifndef BIG
	.text
	.globl	_start
_start:
	call	farfn
	lretw
.else
	.text
	.globl	farfn
farfn:
	lretw
	.zero	65530
.endif
