; Relocations in 68k Mach-O objects for NeXTSTEP. The 68k is big-endian, so
; r_symbolnum is in the high 24 bits of the second word of each relocation
; entry and r_type in the low four bits, as on the PowerPC.

; RUN: llvm-mc -triple m68k-next-nextstep3 -filetype=obj %s -o %t.o
; RUN: llvm-readobj -h -r %t.o | FileCheck %s
; RUN: llvm-mc -triple m68k-next-nextstep3 -mcpu=M68040 -filetype=obj %s -o %t.040.o
; RUN: llvm-readobj -h %t.040.o | FileCheck %s --check-prefix=CPU040

; CHECK:      Format: Mach-O m68k
; CHECK:      Magic: Magic (0xFEEDFACE)
; CHECK-NEXT: CpuType: 0x6
; CHECK-NEXT: CpuSubType: 0x1
; CHECK-NEXT: CpuCapabilities: 0x0
; CHECK-NEXT: FileType: Relocatable (0x1)

; CPU040: CpuSubType: 0x2

; CHECK:      Relocations [
; CHECK-NEXT:   Section __text {
; CHECK-NEXT:     0x14 0 2 1  0 _ext
; CHECK-NEXT:     0xE 0 2 0  0 __data
; CHECK-NEXT:     0x8 0 2 1  0 _ext
; CHECK-NEXT:   }
; CHECK-NEXT:   Section __data {
; CHECK-NEXT:     0x4 0 2 0  0 __text
; CHECK-NEXT:     0x0 0 2 1  0 _ext
; CHECK-NEXT:   }
; CHECK-NEXT: ]

	.text
	.globl	_f
_f:
	move.l	#0, %d0
	jsr	_ext
	move.l	_local, %d0
	move.l	#_ext+8, %d1
	rts

	.data
_local:
	.long	_ext
	.long	_f

; The addend of _ext+8 stays in the instruction, and _local is the address
; of the __data section (after the 26 bytes of __text).
; RUN: llvm-objdump -d %t.o | FileCheck %s --check-prefix=DIS
; DIS:      jsr $0
; DIS-NEXT: move.l $1a, %d0
; DIS-NEXT: move.l #8, %d1
