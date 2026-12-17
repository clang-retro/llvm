; RUN: llc -mtriple=ia64-unknown-linux-gnu -O2 < %s | FileCheck %s
; RUN: llc -mtriple=ia64-unknown-linux-gnu -O2 -ia64-data-spec=none < %s | FileCheck %s --check-prefix=NONE
; RUN: llc -mtriple=ia64-unknown-linux-gnu -O2 -ia64-data-spec=all < %s | FileCheck %s --check-prefix=ALL

; Data speculation: the loads of x go above the stores to y, which can alias
; them, as ldfd.a. A ldfd.c.clr with the same target register stays where the
; load was.

; CHECK-LABEL: axpy4#:
; CHECK: ldfd.a [[A:f[0-9]+]] = [[[P:r[0-9]+]]]
; CHECK: stfd
; CHECK: ldfd.c.clr [[A]] = [[[P]]]
; CHECK: fma.d f{{[0-9]+}} = f8, [[A]],
; NONE-LABEL: axpy4#:
; NONE-NOT: .a
; NONE-NOT: .c.clr
; NONE: br.ret
define void @axpy4(ptr %x, ptr %y, double %a) {
  %x0 = load double, ptr %x
  %y0 = load double, ptr %y
  %m0 = fmul contract double %a, %x0
  %s0 = fadd contract double %m0, %y0
  store double %s0, ptr %y
  %px1 = getelementptr double, ptr %x, i64 1
  %py1 = getelementptr double, ptr %y, i64 1
  %x1 = load double, ptr %px1
  %y1 = load double, ptr %py1
  %m1 = fmul contract double %a, %x1
  %s1 = fadd contract double %m1, %y1
  store double %s1, ptr %py1
  ret void
}

; A load after a store to the same address is not speculated.
; CHECK-LABEL: same#:
; CHECK-NOT: .a
; CHECK: br.ret
define double @same(ptr %p, double %v) {
  store double %v, ptr %p
  %l = load double, ptr %p
  ret double %l
}

; A volatile load and a load after a call are not speculated.
; CHECK-LABEL: barriers#:
; CHECK-NOT: .c.clr
; CHECK: br.ret
declare void @g()
define double @barriers(ptr %p, ptr %q, double %v) {
  store double %v, ptr %q
  %a = load volatile double, ptr %p
  store double %v, ptr %q
  call void @g()
  %pb = getelementptr double, ptr %p, i64 1
  %b = load double, ptr %pb
  %s = fadd double %a, %b
  ret double %s
}

; Integer loads are speculated only with -ia64-data-spec=all.
; CHECK-LABEL: ints#:
; CHECK-NOT: ld8.a
; CHECK: br.ret
; ALL-LABEL: ints#:
; ALL: ld8.a [[R:r[0-9]+]] = [[[Q:r[0-9]+]]]
; ALL: st8
; ALL: ld8.c.clr [[R]] = [[[Q]]]
define i64 @ints(ptr %p, ptr %q, i64 %v) {
  store i64 %v, ptr %p
  %l = load i64, ptr %q
  %r = mul i64 %l, %l
  ret i64 %r
}
