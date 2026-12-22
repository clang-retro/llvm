# REQUIRES: x86
# /lldlayout (clang-retro, for omf-ld's VxD output) writes the 32-bit
# absolute and relative relocations to symbols in output sections, and the
# symbols, static ones too. A relocation to an absolute symbol is left out.

# RUN: llvm-mc -triple=i386-pc-win32 -filetype=obj %s -o %t.obj
# RUN: lld-link /machine:x86 /dll /noentry /nodefaultlib /safeseh:no \
# RUN:   /out:%t.dll /lldlayout:%t.txt %t.obj
# RUN: FileCheck %s < %t.txt

# CHECK:      rel 1001
# CHECK-NEXT: abs 1006
# CHECK-NEXT: abs 2000
# CHECK-NEXT: sym 1000 _main {{.*}}.obj
# CHECK-NEXT: sym 1010 _helper {{.*}}.obj
# CHECK-NEXT: sym 2000 _ptr {{.*}}.obj
# CHECK-NOT:  {{.}}

	.text
	.globl	_main
_main:
	call	_helper
	movl	$_ptr, %eax
	movl	$abs, %eax
	ret

	.section	.text$b,"xr"
_helper:
	ret

	.data
	.globl	_ptr
_ptr:
	.long	_helper
	.set	abs, 0x1234
