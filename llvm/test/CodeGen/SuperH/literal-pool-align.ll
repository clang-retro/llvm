; RUN: llc -mtriple=sh4-pc-wince5.0-gnu -mcpu=sh4 < %s | FileCheck %s

; mova needs a 4-byte aligned target. The pool puts the 2-byte entry of
; mov.w first, then aligns the entry that mova uses.

; CHECK-LABEL: f:
; CHECK: mova .LCPI0_1,r0
; CHECK: mov.w .LCPI0_0,r0
; CHECK: .LCPI0_0:
; CHECK-NEXT: .word 1000
; CHECK-NEXT: .p2align 2
; CHECK-NEXT: .LCPI0_1:
; CHECK-NEXT: .long 309237645
define i32 @f(ptr %p, double %x) {
  %d = fadd double %x, 1.234500e+00
  store double %d, ptr %p
  ret i32 1000
}
