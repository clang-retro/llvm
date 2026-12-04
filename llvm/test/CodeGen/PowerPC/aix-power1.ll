; The POWER architecture (-mcpu=rios1, AIX 3): no PowerPC-only instructions.
; RUN: llc -mtriple=powerpc-ibm-aix3.2 -mcpu=rios1 -verify-machineinstrs < %s \
; RUN:   | FileCheck %s
; RUN: llc -mtriple=powerpc-ibm-aix3.2 -mcpu=rios1 -O0 < %s \
; RUN:   | FileCheck %s --check-prefix=NONE
; NONE-NOT: {{^[[:space:]]+(subf|extsb|divw|divwu|mulhw|mulhwu|fadds|fsubs|fmuls|fdivs|fmadds|fctiwz|stfiwx|lwarx|stwcx\.|sync|lwsync) }}

; CHECK-LABEL: .sdiv:
; CHECK: bl .__divsi3
define i32 @sdiv(i32 %a, i32 %b) {
  %r = sdiv i32 %a, %b
  ret i32 %r
}

; CHECK-LABEL: .urem:
; CHECK: bl .__umodsi3
define i32 @urem(i32 %a, i32 %b) {
  %r = urem i32 %a, %b
  ret i32 %r
}

; Division by a constant needs mulhw on PowerPC.
; CHECK-LABEL: .div7:
; CHECK: bl .__divsi3
define i32 @div7(i32 %a) {
  %r = sdiv i32 %a, 7
  ret i32 %r
}

; subf becomes neg and add, or not, add and not, leaving the carry alone.
; CHECK-LABEL: .sub:
; CHECK-NOT: subf
; CHECK: not 3, 3
; CHECK-NEXT: add 3, 3, 4
; CHECK-NEXT: not 3, 3
define i32 @sub(i32 %a, i32 %b) {
  %r = sub i32 %a, %b
  ret i32 %r
}

; CHECK-LABEL: .sub_other:
; CHECK: neg [[R:[0-9]+]], 3
; CHECK-NEXT: add 3, [[R]], 4
define i32 @sub_other(i32 %a, i32 %b, i32 %c) {
  %r = sub i32 %b, %a
  ret i32 %r
}

; CHECK-LABEL: .sextload:
; CHECK: lbz 3, 0(3)
; CHECK-NEXT: slwi 3, 3, 24
; CHECK-NEXT: srawi 3, 3, 24
define i32 @sextload(ptr %p) {
  %c = load i8, ptr %p
  %r = sext i8 %c to i32
  ret i32 %r
}

; Single-precision arithmetic in double, then rounded.
; CHECK-LABEL: .fmul:
; CHECK: fmul 0, 1, 2
; CHECK-NEXT: frsp 1, 0
define float @fmul(float %a, float %b) {
  %r = fmul float %a, %b
  ret float %r
}

; CHECK-LABEL: .fptosi:
; CHECK: bl .__fixdfsi
define i32 @fptosi(double %d) {
  %r = fptosi double %d to i32
  ret i32 %r
}

; CHECK-LABEL: .mul64:
; CHECK: bl .__muldi3
define i64 @mul64(i64 %a, i64 %b) {
  %r = mul i64 %a, %b
  ret i64 %r
}

; A uniprocessor without load-reserve: atomics are plain memory operations.
; CHECK-LABEL: .xchg:
; CHECK-NOT: lwarx
; CHECK: lwz
; CHECK: stw
define i32 @xchg(ptr %p, i32 %v) {
  %old = atomicrmw xchg ptr %p, i32 %v seq_cst
  fence seq_cst
  ret i32 %old
}
