; The syntax of GNU as for 68k. The encodings are those of GNU as 2.42
; (m68k-linux-gnu-as -m68020).
; RUN: llvm-mc -triple=m68k -mcpu=M68020 -show-encoding %s | FileCheck %s
; RUN: not llvm-mc -triple=m68k -mcpu=M68000 %s -o /dev/null 2>&1 \
; RUN:   | FileCheck %s --check-prefix=M68000
; RUN: not llvm-mc -triple=m68k -mcpu=M68020 --defsym=BAD=1 %s -o /dev/null 2>&1 \
; RUN:   | FileCheck %s --check-prefix=BAD

; GNU mnemonics: the size without a dot, "mov" for "move", capital letters.
; CHECK:      move.l	%d0, %d1
; CHECK-SAME: encoding: [0x22,0x00]
movel	%d0, %d1
; CHECK:      move.l	%d0, %d1
; CHECK-SAME: encoding: [0x22,0x00]
movl	%d0, %d1
; CHECK:      move.w	%d0, %d1
; CHECK-SAME: encoding: [0x32,0x00]
movw	%d0, %d1
; CHECK:      move.b	%d0, %d1
; CHECK-SAME: encoding: [0x12,0x00]
movb	%d0, %d1
; CHECK:      move.l	%d0, %d1
; CHECK-SAME: encoding: [0x22,0x00]
MOVE.L	%d0, %d1
; CHECK:      movem.l	%d2-%d4/%a2, -(%sp)
; CHECK-SAME: encoding: [0x48,0xe7,0x38,0x20]
moveml	%d2-%d4/%a2, -(%sp)
; CHECK:      movem.l	(%sp)+, %d2-%d4/%a2
; CHECK-SAME: encoding: [0x4c,0xdf,0x04,0x1c]
movml	(%sp)+, %d2-%d4/%a2
; CHECK:      add.l	%d3, %d1
; CHECK-SAME: encoding: [0xd2,0x83]
addl	%d3, %d1
; CHECK:      addx.l	%d0, %d4
; CHECK-SAME: encoding: [0xd9,0x80]
addxl	%d0, %d4
; CHECK:      sub.l	%d0, %d1
; CHECK-SAME: encoding: [0x92,0x80]
subl	%d0, %d1
; CHECK:      clr.l	%d0
; CHECK-SAME: encoding: [0x42,0x80]
clrl	%d0
; CHECK:      cmp.l	%d0, %d1
; CHECK-SAME: encoding: [0xb2,0x80]
cmpl	%d0, %d1
; MIT addressing.
; CHECK:      move.l	(%a2)+, %d1
; CHECK-SAME: encoding: [0x22,0x1a]
movel	%a2@+, %d1
; CHECK:      move.l	-(%a2), %d1
; CHECK-SAME: encoding: [0x22,0x22]
movel	%a2@-, %d1
; CHECK:      move.l	(%a2), %d1
; CHECK-SAME: encoding: [0x22,0x12]
movel	%a2@, %d1
; CHECK:      move.l	(8,%a2), %d1
; CHECK-SAME: encoding: [0x22,0x2a,0x00,0x08]
movel	%a2@(8), %d1
; CHECK:      move.l	(8,%a2,%d0), %d1
; CHECK-SAME: encoding: [0x22,0x32,0x08,0x08]
movel	%a2@(8,%d0:l), %d1
; CHECK:      move.l	%d1, (%a3)+
; CHECK-SAME: encoding: [0x26,0xc1]
movel	%d1, %a3@+
; ADD, SUB, AND and OR with (An)+ and -(An).
; CHECK:      add.l	%d1, (%a3)+
; CHECK-SAME: encoding: [0xd3,0x9b]
addl	%d1, %a3@+
; CHECK:      add.l	%d1, -(%a3)
; CHECK-SAME: encoding: [0xd3,0xa3]
addl	%d1, %a3@-
; CHECK:      add.l	%d1, (%a3)+
; CHECK-SAME: encoding: [0xd3,0x9b]
add.l	%d1, (%a3)+
; CHECK:      add.l	%d1, -(%a3)
; CHECK-SAME: encoding: [0xd3,0xa3]
add.l	%d1, -(%a3)
; CHECK:      sub.w	%d1, (%a3)+
; CHECK-SAME: encoding: [0x93,0x5b]
sub.w	%d1, (%a3)+
; CHECK:      and.b	%d1, -(%a3)
; CHECK-SAME: encoding: [0xc3,0x23]
and.b	%d1, -(%a3)
; CHECK:      or.l	%d1, (%a3)+
; CHECK-SAME: encoding: [0x83,0x9b]
or.l	%d1, (%a3)+
; CHECK:      add.l	(%a2)+, %d1
; CHECK-SAME: encoding: [0xd2,0x9a]
add.l	(%a2)+, %d1
; CHECK:      sub.l	-(%a2), %d1
; CHECK-SAME: encoding: [0x92,0xa2]
sub.l	-(%a2), %d1
; 68020 multiply and divide with a register pair.
; CHECK:      mulu.l	%d2, %d4:%d1
; CHECK-SAME: encoding: [0x4c,0x02,0x14,0x04]
mulul	%d2, %d4:%d1
; CHECK:      mulu.l	%d2, %d4:%d1
; CHECK-SAME: encoding: [0x4c,0x02,0x14,0x04]
mulu.l	%d2, %d4:%d1
; CHECK:      muls.l	%d2, %d4:%d1
; CHECK-SAME: encoding: [0x4c,0x02,0x1c,0x04]
muls.l	%d2, %d4:%d1
; CHECK:      divu.l	%d2, %d4:%d1
; CHECK-SAME: encoding: [0x4c,0x42,0x14,0x04]
divu.l	%d2, %d4:%d1
; CHECK:      divs.l	%d2, %d4:%d1
; CHECK-SAME: encoding: [0x4c,0x42,0x1c,0x04]
divs.l	%d2, %d4:%d1
; EXG.
; CHECK:      exg	%d0, %d1
; CHECK-SAME: encoding: [0xc1,0x41]
exg	%d0, %d1
; CHECK:      exg	%a0, %a1
; CHECK-SAME: encoding: [0xc1,0x49]
exg	%a0, %a1
; CHECK:      exg	%d2, %a3
; CHECK-SAME: encoding: [0xc5,0x8b]
exg	%d2, %a3

; The register pair forms need the 68020.
; M68000: error: instruction requires a CPU feature not currently enabled
; M68000-NEXT: mulul

.ifdef BAD
; BAD: error: invalid instruction
; BAD-NEXT: movez
movez	%d0, %d1
; BAD: error: invalid instruction
; BAD-NEXT: foo
foo
.endif
