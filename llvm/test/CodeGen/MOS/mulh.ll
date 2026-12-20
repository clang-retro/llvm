; The 64-bit high multiply lowers to four calls of the 64-bit multiply
; (__muldi3) on 32-bit halves. The generic lowering makes a 128-bit multiply,
; which is three times as large on the 6502.
; RUN: llc -verify-machineinstrs < %s | FileCheck %s

target datalayout = "e-m:e-p:16:8-p1:8:8-i16:8-i32:8-i64:8-f32:8-f64:8-a:8-Fi8-n8"
target triple = "mos"

define i64 @umulh_i64(i64 %a, i64 %b) {
; CHECK-LABEL: umulh_i64:
; CHECK-COUNT-4: jsr __muldi3
; CHECK-NOT:     jsr
; CHECK:         rts
entry:
  %r = call i64 @llvm.umulh.i64(i64 %a, i64 %b)
  ret i64 %r
}

; The signed high multiply is the unsigned one with a correction for each
; negative operand.
define i64 @smulh_i64(i64 %a, i64 %b) {
; CHECK-LABEL: smulh_i64:
; CHECK-COUNT-4: jsr __muldi3
; CHECK-NOT:     jsr
; CHECK:         rts
entry:
  %r = call i64 @llvm.smulh.i64(i64 %a, i64 %b)
  ret i64 %r
}
