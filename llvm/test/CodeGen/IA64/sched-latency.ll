; RUN: llc -mtriple=ia64 < %s | FileCheck %s
; RUN: llc -mtriple=ia64 -mcpu=itanium2 < %s | FileCheck %s

; The machine schedulers use the Itanium 2 model. An FP load takes 6 cycles
; and an fmpy 4, so the schedulers start the four loads before the first
; fmpy, and the loads are not barriers to each other.

; CHECK-LABEL: dot2#:
; CHECK:       ldfd f6 = [r32]
; CHECK-NEXT:  ldfd f7 = [r33]
; CHECK-NEXT:  ;;
; CHECK-NEXT:  ldfd f8 = [r3]
; CHECK-NEXT:  ldfd f9 = [r8]
; CHECK-NEXT:  fmpy.d f6 = f6, f7
; CHECK-NEXT:  ;;
; CHECK-NEXT:  fmpy.d f7 = f8, f9

define double @dot2(ptr %a, ptr %b) {
  %pa1 = getelementptr double, ptr %a, i64 1
  %pb1 = getelementptr double, ptr %b, i64 1
  %a0 = load double, ptr %a
  %b0 = load double, ptr %b
  %m0 = fmul double %a0, %b0
  %a1 = load double, ptr %pa1
  %b1 = load double, ptr %pb1
  %m1 = fmul double %a1, %b1
  %s = fadd double %m0, %m1
  ret double %s
}
