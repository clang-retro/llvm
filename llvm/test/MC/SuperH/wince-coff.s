# RUN: llvm-mc -triple=sh4-pc-wince5.0-gnu -filetype=obj %s -o %t.o
# RUN: llvm-readobj --file-headers -r %t.o | FileCheck %s
# RUN: llvm-objdump -d %t.o | FileCheck %s --check-prefix=DIS
# RUN: llvm-mc -triple=sh3-pc-wince5.0-gnu -filetype=obj %s -o %t3.o
# RUN: llvm-readobj --file-headers %t3.o | FileCheck %s --check-prefix=SH3

## Windows CE on SuperH: COFF objects with machine SH4 (0x1A6) or SH3
## (0x1A2). The calls load the address from a literal word, which has an
## IMAGE_REL_SH3_DIRECT32 relocation. .rva gives IMAGE_REL_SH3_DIRECT32_NB.

# CHECK: Machine: IMAGE_FILE_MACHINE_SH4 (0x1A6)
# CHECK:      Relocations [
# CHECK-NEXT:   Section (1) .text {
# CHECK-NEXT:     0xC IMAGE_REL_SH3_DIRECT32 Sleep
# CHECK-NEXT:   }
# CHECK-NEXT:   Section (2) .data {
# CHECK-NEXT:     0x0 IMAGE_REL_SH3_DIRECT32 main
# CHECK-NEXT:     0x4 IMAGE_REL_SH3_DIRECT32_NB main
# CHECK-NEXT:   }
# CHECK-NEXT: ]

# SH3: Machine: IMAGE_FILE_MACHINE_SH3 (0x1A2)

# DIS: file format coff-sh
# DIS: 02 d1 mov.l 0xc,r1
# DIS-NEXT: 0b 41 jsr @r1

	.text
	.globl	main
	.p2align 2
main:
	mov.l	.LCPI0_0,r1
	jsr	@r1
	nop
	rts
	nop
	.p2align 2
.LCPI0_0:
	.long	Sleep

	.data
	.long	main
	.rva	main
