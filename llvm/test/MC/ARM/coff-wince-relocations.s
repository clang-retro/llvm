@ Windows CE on ARM: ARM-state code in IMAGE_FILE_MACHINE_ARM objects, with
@ the ARM-state branch and MOVW/MOVT relocations.

@ RUN: llvm-mc -triple armv7-pc-wince7.0-gnu -filetype=obj %s -o %t.o
@ RUN: llvm-readobj -h -r %t.o | FileCheck %s
@ RUN: llvm-objdump -d %t.o | FileCheck %s --check-prefix=DISASM

@ CHECK: Format: COFF-ARM
@ CHECK: Arch: arm
@ CHECK: Machine: IMAGE_FILE_MACHINE_ARM (0x1C0)
@ CHECK:      Relocations [
@ CHECK-NEXT:   Section (1) .text {
@ CHECK-NEXT:     0x0 IMAGE_REL_ARM_BRANCH24 external
@ CHECK-NEXT:     0x8 IMAGE_REL_ARM_BRANCH24 external
@ CHECK-NEXT:     0x10 IMAGE_REL_ARM_MOV32A data
@ CHECK-NEXT:     0x1C IMAGE_REL_ARM_ADDR32 data
@ CHECK-NEXT:     0x20 IMAGE_REL_ARM_SECREL data
@ CHECK-NEXT:   }
@ CHECK-NEXT: ]

@ The branch field of an external call is 0: the linker adds the target.
@ DISASM: eb000000 bl
@ DISASM: ea000003 b
@ DISASM: 1b000000 blne
@ DISASM: e3001000 movw r1, #0x0
@ DISASM: e3401000 movt r1, #0x0
@ DISASM: e12fff1e bx lr

	.text
	.globl	main
	.p2align	2
main:
	bl	external
	b	local
	blne	external
	ldr	r0, .Lpool
	movw	r1, :lower16:data
	movt	r1, :upper16:data
local:
	bx	lr
	.p2align	2
.Lpool:
	.long	data
	.secrel32	data
	.data
data:
	.long	0
