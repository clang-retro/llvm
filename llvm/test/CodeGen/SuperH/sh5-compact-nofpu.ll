; RUN: llc -mtriple=sh5eb-unknown-elf -mcpu=sh5-nofpu < %s | FileCheck %s

; Without an FPU, a float is in a general register slot.
; CHECK-LABEL: fslot:
; CHECK: rts
; CHECK-NEXT: mov r3,r2
define float @fslot(float %a, float %b) {
  ret float %b
}


