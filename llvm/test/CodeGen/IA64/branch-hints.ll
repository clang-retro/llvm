; RUN: llc -mtriple=ia64 -O2 < %s | FileCheck %s
; RUN: llc -mtriple=ia64 -O2 -ia64-branch-hints=false < %s \
; RUN:   | FileCheck %s --check-prefix=OFF

; IA64BranchHints gives each conditional branch the hint of the probability
; that it is taken: < 2% .spnt, < 50% .dpnt, < 98% .dptk, else .sptk.

declare void @f()
declare void @g()

; Taken 1 time in 1000: static not taken.
; CHECK-LABEL: rare#:
; CHECK: br.cond.spnt
; OFF-LABEL: rare#:
; OFF: br.cond.sptk
define void @rare(i64 %x) {
  %c = icmp eq i64 %x, 0
  br i1 %c, label %a, label %b, !prof !0
a:
  call void @f()
  ret void
b:
  call void @g()
  ret void
}

; Taken 3 times in 10: dynamic not taken.
; CHECK-LABEL: maybe#:
; CHECK: br.cond.dpnt
define void @maybe(i64 %x) {
  %c = icmp eq i64 %x, 0
  br i1 %c, label %a, label %b, !prof !1
a:
  call void @f()
  ret void
b:
  call void @g()
  ret void
}

; A loop back edge with an unknown count: dynamic taken.
; CHECK-LABEL: strlen8#:
; CHECK: br.cond.dptk
define i64 @strlen8(ptr %p) {
entry:
  br label %loop
loop:
  %i = phi i64 [0, %entry], [%i1, %loop]
  %q = getelementptr i8, ptr %p, i64 %i
  %v = load i8, ptr %q
  %i1 = add i64 %i, 1
  %z = icmp ne i8 %v, 0
  br i1 %z, label %loop, label %done
done:
  ret i64 %i
}

!0 = !{!"branch_weights", i32 1, i32 999}
!1 = !{!"branch_weights", i32 30, i32 70}
