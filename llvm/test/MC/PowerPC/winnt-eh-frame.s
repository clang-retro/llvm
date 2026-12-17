# The COFF object streamer writes the .eh_frame section of the CFI
# directives, for the C++ exceptions of Windows NT on PowerPC.

# RUN: llvm-mc -triple=powerpcle-pc-windows-gnu -filetype=obj %s -o %t.obj
# RUN: llvm-readobj -S -r %t.obj | FileCheck %s

# CHECK:      Name: .eh_frame
# CHECK:      Section ({{[0-9]+}}) .eh_frame {
# CHECK-NEXT:   0x1C IMAGE_REL_PPC_ADDR32 .text (0)
# CHECK-NEXT: }

	.text
	.globl	..f
..f:
	.cfi_startproc
	mflr 0
	stwu 1, -64(1)
	stw 0, 60(1)
	.cfi_def_cfa_offset 64
	.cfi_offset lr, -4
	addi 1, 1, 64
	lwz 0, -4(1)
	mtlr 0
	blr
	.cfi_endproc
