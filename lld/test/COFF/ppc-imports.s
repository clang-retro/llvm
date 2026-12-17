# REQUIRES: ppc

# Windows NT on PowerPC: the ".toc" sections, ".TOC.", the import glue
# "..name" and the import descriptor "name", the TOC restore after a call to
# the glue, the entry point at a descriptor, and the base relocations.

# RUN: rm -rf %t && split-file %s %t && cd %t
# RUN: llvm-mc -triple powerpcle-pc-windows-msvc -filetype=obj main.s -o main.obj
# RUN: llvm-dlltool -m ppc -d user32.def -l user32.lib
# RUN: llvm-nm user32.lib | FileCheck %s --check-prefix=LIB
# RUN: lld-link /machine:ppc /entry:main /subsystem:console main.obj user32.lib /out:main.exe
# RUN: llvm-readobj --file-headers --coff-basereloc main.exe | FileCheck %s --check-prefix=HDR
# RUN: llvm-objdump -d -s main.exe | FileCheck %s

# LIB: T ..MessageBoxA
# LIB: T MessageBoxA
# LIB: T __imp_MessageBoxA

# HDR: Machine: IMAGE_FILE_MACHINE_POWERPC (0x1F0)
# HDR: AddressOfEntryPoint: 0x1000
# HDR:      Type: HIGHLOW
# HDR-NEXT: Address: 0x1000
# HDR:      Type: HIGHLOW
# HDR-NEXT: Address: 0x1004
# HDR:      Type: HIGHLOW
# HDR-NEXT: Address: 0x103C
# HDR:      Type: HIGHLOW
# HDR-NEXT: Address: 0x1040
# HDR:      Type: HIGHLOW
# HDR-NEXT: Address: 0x1064
# HDR:      Type: HIGHLOW
# HDR-NEXT: Address: 0x1068
# HDR:      Type: HIGHLOW
# HDR-NEXT: Address: 0x2054
# HDR:      Type: HIGHLOW
# HDR-NEXT: Address: 0x2058
# HDR:      Type: HIGHLOW
# HDR-NEXT: Address: 0x205C

## The descriptor of main: the code and .TOC. (0x402054 + 0x8000).
# CHECK:      Contents of section .text:
# CHECK-NEXT: 401000 08104000 54a04000
## The descriptor of MessageBoxA: the glue and .TOC.
# CHECK:      401060 {{.*}} 48104000 54a04000
## The TOC: var, the descriptor of MessageBoxA, and the IAT slot of the glue.
# CHECK:      402050 00000000 00304000 64104000 30204000

# CHECK:      401014: 00 80 62 80   lwz 3, -32768(2)
# CHECK-NEXT: 401018: 31 00 00 48   bl 0x401048
# CHECK-NEXT: 40101c: 04 00 41 80   lwz 2, 4(1)
# CHECK-NEXT: 401020: 25 00 00 48   bl 0x401044
# CHECK-NEXT: 401024: 00 00 00 60   nop
# CHECK-NEXT: 401028: 04 80 82 80   lwz 4, -32764(2)

# CHECK:      401048: 08 80 62 81   lwz 11, -32760(2)
# CHECK-NEXT: 40104c: 00 00 6b 81   lwz 11, 0(11)
# CHECK-NEXT: 401050: 00 00 8b 81   lwz 12, 0(11)
# CHECK-NEXT: 401054: 04 00 41 90   stw 2, 4(1)
# CHECK-NEXT: 401058: a6 03 89 7d   mtctr 12
# CHECK-NEXT: 40105c: 04 00 4b 80   lwz 2, 4(11)
# CHECK-NEXT: 401060: 20 04 80 4e   bctr

#--- user32.def
LIBRARY user32.dll
EXPORTS
MessageBoxA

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
	lwz 3, .LC0@toc(2)
	bl ..MessageBoxA
	nop
	bl ..local
	nop
	lwz 4, .LC1@toc(2)
	addi 1, 1, 64
	lwz 0, -4(1)
	mtlr 0
	blr

	.globl	local
local:
	.long	..local
	.long	.TOC.
	.globl	..local
..local:
	blr

	.data
	.globl	var
var:
	.long	42

	.section	.toc,"dr"
	.p2align	2
.LC0:
	.long	var
.LC1:
	.long	MessageBoxA
