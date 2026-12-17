# REQUIRES: mips
## Windows CE on MIPS: the machine type is IMAGE_FILE_MACHINE_R4000, as on
## Windows NT. The CE subsystem gives the CE default image base (0x10000).
## A jal to a function that is not on a 16-byte boundary must keep the low
## bits of the word index.

# RUN: split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -triple=mipsel-pc-wince5.0-gnu -filetype=obj main.s -o main.o
# RUN: llvm-dlltool -m r4000 -d coredll.def -l coredll.a
# RUN: lld-link /out:main.exe /subsystem:windowsce /entry:mainCRTStartup \
# RUN:   main.o coredll.a
# RUN: llvm-readobj --file-headers --coff-imports main.exe \
# RUN:   | FileCheck %s --check-prefix=HDR
# RUN: llvm-objdump -d --no-show-raw-insn main.exe | FileCheck %s --check-prefix=DISASM

# HDR: Machine: IMAGE_FILE_MACHINE_R4000 (0x166)
# HDR: ImageBase: 0x10000
# HDR: Subsystem: IMAGE_SUBSYSTEM_WINDOWS_CE_GUI (0x9)
# HDR: Name: COREDLL.dll
# HDR: Symbol: Sleep (0)

# DISASM:      11004: jal 0x11014
# DISASM:      1100c: jal 0x11018
# DISASM:      11014: jr $ra
# DISASM-NEXT: 11018: jal 0x11028
# DISASM:      11028: lui $8, 0x1
# DISASM-NEXT: 1102c: lw $8, 0x2030($8)
# DISASM-NEXT: 11030: jr $8

#--- main.s
	.set noreorder
	.text
	.globl	mainCRTStartup
	.p2align 2
mainCRTStartup:
	nop
	jal	f4
	nop
	jal	f8
	nop
	.p2align 2
f4:
	jr	$ra
f8:
	jal	Sleep
	nop
	jr	$ra
	nop

#--- coredll.def
LIBRARY COREDLL.dll
EXPORTS
Sleep
