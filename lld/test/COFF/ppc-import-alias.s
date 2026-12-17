# REQUIRES: ppc

# Windows NT on PowerPC: an alias in a .def file ("name == target") makes a
# weak alias for the import descriptor, for the import address, and for the
# import glue ("..name"). A call to the glue of the alias goes to the glue
# of the target. An undefined symbol in an object with CodeView line tables
# is shown with its file and line.

# RUN: rm -rf %t && split-file %s %t && cd %t
# RUN: llvm-mc -triple powerpcle-pc-windows-msvc -filetype=obj main.s -o main.obj
# RUN: llvm-mc -triple powerpcle-pc-windows-msvc -filetype=obj undef.s -o undef.obj
# RUN: llvm-dlltool -m ppc -d user32.def -l user32.lib
# RUN: llvm-nm user32.lib | FileCheck %s --check-prefix=LIB
# RUN: lld-link /machine:ppc /entry:main /subsystem:console main.obj user32.lib /out:main.exe
# RUN: llvm-objdump -d main.exe | FileCheck %s
# RUN: not lld-link /machine:ppc /entry:main /subsystem:console undef.obj /out:undef.exe 2>&1 | FileCheck %s --check-prefix=UNDEF

# LIB:      U MessageBoxA
# LIB-NEXT: W MsgBox
# LIB:      U ..MessageBoxA
# LIB-NEXT: W ..MsgBox
# LIB:      U __imp_MessageBoxA
# LIB-NEXT: W __imp_MsgBox

# CHECK:      401014: 19 00 00 48   bl 0x40102c
# CHECK-NEXT: 401018: 04 00 41 80   lwz 2, 4(1)
# CHECK:      40102c: 00 80 62 81   lwz 11, -32768(2)
# CHECK:      401044: 20 04 80 4e   bctr

# UNDEF:      error: undefined symbol: ..missing
# UNDEF-NEXT: >>> referenced by file.c:7
# UNDEF-NEXT: >>>               undef.obj:(..main)

#--- user32.def
LIBRARY user32.dll
EXPORTS
MessageBoxA
MsgBox == MessageBoxA

#--- main.s
	.text
	.globl	main
	.p2align	2
main:
	.long	..main
	.long	.TOC.
	.globl	..main
..main:
	mflr 0
	stwu 1, -64(1)
	stw 0, 60(1)
	bl ..MsgBox
	nop
	addi 1, 1, 64
	lwz 0, -4(1)
	mtlr 0
	blr

#--- undef.s
	.cv_file	1 "file.c" "EDA15C78BB573E49E685D8549286F33C" 1
	.text
	.globl	main
	.p2align	2
main:
	.long	..main
	.long	.TOC.
	.globl	..main
..main:
	.cv_func_id 0
	.cv_loc	0 1 7 0
	bl ..missing
	nop
	blr
.Lend:
	.section	.debug$S,"dr"
	.p2align	2
	.long	4
	.cv_linetable	0, ..main, .Lend
	.cv_filechecksums
	.cv_stringtable
