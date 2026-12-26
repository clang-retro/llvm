; RUN: llvm-mc -triple m68k --mcpu=M68020 -filetype=obj %s -o - \
; RUN:   | llvm-objdump -d - | FileCheck %s

; In the full extension word format, the PC value is the address of the
; extension word. The base displacement comes 2 bytes later. Make sure that
; a resolved label gets the displacement from the extension word.

; CHECK:      0: 43 fb 09 70 00 00 00 0c  lea (12,%pc), %a1
; CHECK-NEXT: 8: 21 49 00 04  move.l %a1, (4,%a0)
; CHECK-NEXT: c: 70 00  moveq #0, %d0
; CHECK-NEXT: e: 4e 71  nop
lea	(1f,%pc), %a1
move.l	%a1, (4,%a0)
moveq	#0, %d0
1:
nop
