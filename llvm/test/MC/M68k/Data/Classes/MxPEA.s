; RUN: llvm-mc -triple=m68k -show-encoding %s | FileCheck %s

; CHECK:      pea  (0,%sp)
; CHECK-SAME: encoding: [0x48,0x6f,0x00,0x00]
pea	(0,%sp)
; CHECK:      pea  (-2,%a0)
; CHECK-SAME: encoding: [0x48,0x68,0xff,0xfe]
pea	(-2,%a0)
