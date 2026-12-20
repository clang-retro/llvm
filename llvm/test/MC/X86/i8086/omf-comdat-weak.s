# OMF has no weak definitions. A weak symbol in a section of its own is a
# "pick any" COMDAT, so that a strong definition of the same name in another
# module replaces it (a program's own operator new replaces libc++abi's). A
# strong symbol in a section of its own stays "no match".
# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj %s -o %t.obj
# RUN: %python %S/Inputs/omfdump.py %t.obj | FileCheck %s

# CHECK: COMDAT '__Znwj' flags=00 attr=10
# CHECK: COMDAT '_strong' flags=00 attr=00

	.section .text.__Znwj,"ax",@progbits
	.weak	__Znwj
__Znwj:
	retw

	.section .text._strong,"ax",@progbits
	.globl	_strong
_strong:
	retw
