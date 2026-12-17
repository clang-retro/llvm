# REQUIRES: arm
## Windows CE on ARM: the machine type is IMAGE_FILE_MACHINE_ARM (0x1C0), not
## ARMNT. The code is ARM code. Calls to imports go through a 3-word ARM thunk.
## MOVW/MOVT pairs use IMAGE_REL_ARM_MOV32A, and the base relocation is
## IMAGE_REL_BASED_ARM_MOV32A (5).

# RUN: split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -triple=armv7-pc-wince7.0-gnu -filetype=obj main.s -o main.o
# RUN: llvm-dlltool -m arm-wince -d coredll.def -l coredll.a
# RUN: lld-link /out:main.exe /subsystem:windowsce /entry:mainCRTStartup \
# RUN:   main.o coredll.a
# RUN: llvm-readobj --file-headers --coff-imports --coff-basereloc main.exe \
# RUN:   | FileCheck %s --check-prefix=HDR
# RUN: llvm-objdump -d main.exe | FileCheck %s --check-prefix=DISASM

## A /base option overrides the CE default.
# RUN: lld-link /out:base.exe /subsystem:windowsce /entry:mainCRTStartup \
# RUN:   /base:0x20000 main.o coredll.a
# RUN: llvm-readobj --file-headers base.exe | FileCheck %s --check-prefix=BASE

# HDR:      Machine: IMAGE_FILE_MACHINE_ARM (0x1C0)
# HDR:      ImageBase: 0x10000
# HDR:      Subsystem: IMAGE_SUBSYSTEM_WINDOWS_CE_GUI (0x9)
# HDR:      Name: COREDLL.dll
# HDR:      Symbol: Sleep (0)
# HDR:      Type: ARM_MOV32(A)
# HDR-NEXT: Address: 0x100C
# HDR:      Type: HIGHLOW
# HDR-NEXT: Address: 0x1018
# HDR:      Type: HIGHLOW
# HDR-NEXT: Address: 0x1024

# DISASM:      11000: eb000005 bl 0x1101c
# DISASM:      1100c: e3031000 movw r1, #0x3000
# DISASM-NEXT: 11010: e3401001 movt r1, #0x1
# DISASM:      1101c: e59fc000 ldr r12, [pc]
# DISASM-NEXT: 11020: e59cf000 ldr pc, [r12]
# DISASM-NEXT: 11024: 00012030

# BASE: ImageBase: 0x20000

#--- main.s
	.text
	.globl	mainCRTStartup
	.p2align 2
mainCRTStartup:
	bl	Sleep
	ldr	r0, .Lpool
	ldr	r0, [r0]
	movw	r1, :lower16:data
	movt	r1, :upper16:data
	bx	lr
	.p2align 2
.Lpool:
	.long	__imp_Sleep

	.data
data:
	.long	mainCRTStartup

#--- coredll.def
LIBRARY COREDLL.dll
EXPORTS
Sleep
