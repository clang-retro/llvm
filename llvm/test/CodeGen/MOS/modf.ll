; RUN: llc -mtriple=mos -verify-machineinstrs < %s | FileCheck %s

; The IR translator makes G_FMODF from llvm.modf. The legalizer must call
; the C library's modf or modff, with a stack temporary for the integer
; part.

define double @modf_f64(double %x, ptr %ip) {
; CHECK-LABEL: modf_f64:
; CHECK: jsr modf
  %r = call { double, double } @llvm.modf.f64(double %x)
  %frac = extractvalue { double, double } %r, 0
  %int = extractvalue { double, double } %r, 1
  store double %int, ptr %ip
  ret double %frac
}

define float @modf_f32(float %x, ptr %ip) {
; CHECK-LABEL: modf_f32:
; CHECK: jsr modff
  %r = call { float, float } @llvm.modf.f32(float %x)
  %frac = extractvalue { float, float } %r, 0
  %int = extractvalue { float, float } %r, 1
  store float %int, ptr %ip
  ret float %frac
}
