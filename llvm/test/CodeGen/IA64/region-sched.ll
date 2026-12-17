; IA64RegionSchedule moves instructions of a successor up into the free
; slots of the block with the branch. The add of %then runs
; in the group of the branch.
; RUN: llc -mtriple=ia64 -O2 < %s | FileCheck %s
; RUN: llc -mtriple=ia64 -O2 -ia64-region-sched=false < %s \
; RUN:   | FileCheck %s --check-prefix=OFF

; If-conversion does not take blocks with calls.
; CHECK-LABEL: f#:
; CHECK:       cmp.ge [[P:p[0-9]+]], p0 = r32, r33
; CHECK:       add {{r[0-9]+}} = r32, r33
; CHECK-NEXT:  ([[P]]) br.cond
; OFF-LABEL:   f#:
; OFF:         br.cond
; OFF:         add {{r[0-9]+}} = r32, r33
declare void @sink(i64)
define void @f(i64 %a, i64 %b) {
entry:
  %c = icmp slt i64 %a, %b
  br i1 %c, label %then, label %else
then:
  %s = add i64 %a, %b
  %t = mul i64 %a, 9
  %u = xor i64 %s, %t
  call void @sink(i64 %u)
  br label %exit
else:
  call void @sink(i64 %b)
  call void @sink(i64 %a)
  br label %exit
exit:
  ret void
}

; A load does not move above the branch: it stays under its predicate.
; CHECK-LABEL: g#:
; CHECK:       cmp.eq
; CHECK:       ;;
; CHECK-NEXT:  (p{{[0-9]+}}) ld8
define i64 @g(ptr %p, i64 %a) {
entry:
  %c = icmp eq i64 %a, 0
  br i1 %c, label %exit, label %then
then:
  %x = load i64, ptr %p
  br label %exit
exit:
  %r = phi i64 [0, %entry], [%x, %then]
  ret i64 %r
}

; An FP load of a successor starts in the branch block as ldfd.sa (control
; speculation). The check load stays where the load was. A NULL pointer
; defers the fault, and the check loads again only on the path that needs
; the value.
; CHECK-LABEL: spec#:
; CHECK:       ldfd.sa [[F:f[0-9]+]] = [r32]
; CHECK:       br.cond
; CHECK:       ldfd.c.clr [[F]] = [r32]
; OFF-LABEL:   spec#:
; OFF-NOT:     ldfd.sa
define double @spec(ptr %p) {
entry:
  %c = icmp eq ptr %p, null
  br i1 %c, label %null, label %load
null:
  call void @sink(i64 3)
  br label %exit
load:
  %x = load double, ptr %p
  %y = fadd double %x, 1.0
  br label %exit
exit:
  %r = phi double [0.5, %null], [%y, %load]
  ret double %r
}
