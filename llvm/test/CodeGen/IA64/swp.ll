; The software pipeliner (MachinePipeliner) runs on counted loops (ar.lc and
; br.cloop). The prologue tests the count with br.cexit: it goes to the
; epilogue if ar.lc is zero, else it takes one iteration from ar.lc.
; RUN: llc -mtriple=ia64 -O2 < %s | FileCheck %s
; RUN: llc -mtriple=ia64 -O2 -ia64-pipeliner=false < %s \
; RUN:   | FileCheck %s --check-prefix=OFF
; RUN: llc -mtriple=ia64 -O2 -filetype=obj < %s | llvm-objcopy -O binary \
; RUN:   --only-section=.text - %t.bin
; RUN: od -A x -t x1 -v %t.bin | FileCheck %s --check-prefix=OBJ

; The load of the next iteration and the add of this one are in one group.
; The kernel is one group (one cycle) for each iteration.
; CHECK-LABEL: sum#:
; CHECK:       mov ar.lc = [[N:r[0-9]+]]
; CHECK:       ld8 [[V:r[0-9]+]] = [r32], 8
; CHECK-NEXT:  ;;
; CHECK-NEXT:  br.cexit.spnt [[EPI:.LBB0_[0-9]+]]
; CHECK-NEXT:  [[KERNEL:.LBB0_[0-9]+]]:
; CHECK-NEXT:  // =>This Inner Loop Header
; CHECK-NEXT:  ;;
; CHECK-NEXT:  add [[S:r[0-9]+]] = [[S]], [[V]]
; CHECK-NEXT:  ld8 [[V]] = [r32], 8
; CHECK-NEXT:  br.cloop.sptk [[KERNEL]]
; CHECK-NEXT:  [[EPI]]:
; CHECK-NEXT:  ;;
; CHECK-NEXT:  add [[S]] = [[S]], [[V]]

; OFF-LABEL:   sum#:
; OFF-NOT:     br.cexit
; OFF:         ld8 {{r[0-9]+}} = [r32], 8
; OFF-NEXT:    ;;
; OFF-NEXT:    add
; OFF-NEXT:    br.cloop.sptk

; br.cexit (B2, btype 6) is a loop branch: it goes only in slot 2. The bundle
; at 0x40 is MIB with a stop (0x11), and slot 2 has br.cexit.spnt (wh = 1).
; OBJ: 000040 11 00 00 00 01 00 00 00 00 02 00 c0 20 00 00 41
define i64 @sum(ptr %a, i64 %n) {
entry:
  %c = icmp sgt i64 %n, 0
  br i1 %c, label %loop, label %exit
loop:
  %i = phi i64 [0, %entry], [%i1, %loop]
  %s = phi i64 [0, %entry], [%s1, %loop]
  %p = getelementptr i64, ptr %a, i64 %i
  %v = load i64, ptr %p
  %s1 = add i64 %s, %v
  %i1 = add i64 %i, 1
  %d = icmp eq i64 %i1, %n
  br i1 %d, label %exit, label %loop
exit:
  %r = phi i64 [0, %entry], [%s1, %loop]
  ret i64 %r
}

; The FP loads use post-increment addresses, so the loaded values are the
; only values that go from one iteration to the next. The kernel is one group
; with the fma and the loads of the next iteration. The fma still waits for
; the loads (6 cycles); rotating registers (Step 5b) let more loads be in
; flight.
; CHECK-LABEL: dot#:
; CHECK:       br.cexit.spnt
; CHECK:       // =>This Inner Loop Header
; CHECK-NEXT:  ;;
; CHECK-NEXT:  fma.d [[ACC:f[0-9]+]] = [[A:f[0-9]+]], [[B:f[0-9]+]], [[ACC]]
; CHECK-NEXT:  ldfd [[A]] = [r32], 8
; CHECK-NEXT:  ldfd [[B]] = [r33], 8
; CHECK-NEXT:  br.cloop.sptk
define double @dot(ptr %a, ptr %b, i64 %n) {
entry:
  %c = icmp sgt i64 %n, 0
  br i1 %c, label %loop, label %exit
loop:
  %i = phi i64 [0, %entry], [%i1, %loop]
  %s = phi double [0.0, %entry], [%s1, %loop]
  %pa = getelementptr double, ptr %a, i64 %i
  %pb = getelementptr double, ptr %b, i64 %i
  %va = load double, ptr %pa
  %vb = load double, ptr %pb
  %m = fmul contract double %va, %vb
  %s1 = fadd contract double %s, %m
  %i1 = add i64 %i, 1
  %d = icmp eq i64 %i1, %n
  br i1 %d, label %exit, label %loop
exit:
  %r = phi double [0.0, %entry], [%s1, %loop]
  ret double %r
}
