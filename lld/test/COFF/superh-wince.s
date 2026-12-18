# REQUIRES: superh
## Windows CE on SuperH: the machine type is IMAGE_FILE_MACHINE_SH4 or
## IMAGE_FILE_MACHINE_SH3. A call to an import goes through a thunk that
## loads the address of the IAT entry from a literal word. The literal word
## and the absolute words have HIGHLOW base relocations.

# RUN: split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -triple=sh4-pc-wince5.0-gnu -filetype=obj main.s -o main.o
# RUN: llvm-dlltool -m sh4 -d coredll.def -l coredll.a
# RUN: lld-link /out:main.exe /subsystem:windowsce /entry:mainCRTStartup \
# RUN:   main.o coredll.a
# RUN: llvm-readobj --file-headers --coff-imports --coff-basereloc main.exe \
# RUN:   | FileCheck %s --check-prefix=HDR
# RUN: llvm-objdump -d -s main.exe | FileCheck %s --check-prefix=DIS

# RUN: llvm-mc -triple=sh3-pc-wince5.0-gnu -filetype=obj main.s -o main3.o
# RUN: llvm-dlltool -m sh3 -d coredll.def -l coredll3.a
# RUN: ld.lld -m shpe -o main3.exe --subsystem windowsce \
# RUN:   --entry mainCRTStartup main3.o coredll3.a
# RUN: llvm-readobj --file-headers main3.exe | FileCheck %s --check-prefix=SH3

# HDR: Machine: IMAGE_FILE_MACHINE_SH4 (0x1A6)
# HDR: ImageBase: 0x10000
# HDR: Subsystem: IMAGE_SUBSYSTEM_WINDOWS_CE_GUI (0x9)
# HDR: Name: COREDLL.dll
# HDR: Symbol: Sleep (0)
# HDR:      Type: HIGHLOW
# HDR-NEXT: Address: 0x100C
# HDR:      Type: HIGHLOW
# HDR-NEXT: Address: 0x1018
# HDR:      Type: HIGHLOW
# HDR-NEXT: Address: 0x3000

## The literal word of the call holds the address of the thunk (0x11010).
## The literal word of the thunk holds the address of the IAT entry
## (0x12030).
# DIS:      11000 02d10b41 09000b00 09000900 10100100
# DIS-NEXT: 11010 01d00260 2b400900 30200100
# DIS:      11010: 01 d0 mov.l 0x11018,r0
# DIS-NEXT: 11012: 02 60 mov.l @r0,r0
# DIS-NEXT: 11014: 2b 40 jmp @r0
# DIS-NEXT: 11016: 09 00 nop

# SH3: Machine: IMAGE_FILE_MACHINE_SH3 (0x1A2)

#--- main.s
	.text
	.globl	mainCRTStartup
	.p2align 2
mainCRTStartup:
	mov.l	.Lsleep,r1
	jsr	@r1
	nop
	rts
	nop
	.p2align 2
.Lsleep:
	.long	Sleep

	.data
	.long	mainCRTStartup

#--- coredll.def
LIBRARY COREDLL.dll
EXPORTS
Sleep
