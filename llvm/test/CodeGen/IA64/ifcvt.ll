; RUN: llc -mtriple=ia64 -O2 < %s | FileCheck %s
; RUN: llc -mtriple=ia64 -O2 -ia64-ifcvt=false < %s | FileCheck %s --check-prefix=NOCVT
; RUN: llc -mtriple=ia64 -O2 -filetype=obj < %s -o /dev/null

; If-conversion: the early if-predicator gives the instructions of a small
; "if" block the predicate of the branch, and the branch goes away. The
; "else" block uses the complement predicate: the compare gets a second
; target. The stop pass lets the two halves write one register in one
; instruction group, because only one of them executes. A value
; that a predicated instruction makes for a PHI writes the PHI register
; directly: when the predicate is false, the register keeps the value of
; the other path.

; NOCVT-LABEL: tri_store#:
; NOCVT: br.cond
; CHECK-LABEL: tri_store#:
; CHECK: cmp.ge p{{[0-9]+}}, [[P:p[0-9]+]] = 5, r33
; CHECK: ([[P]]) st8 [r32] = r33
; CHECK-NOT: br.cond
; CHECK: br.ret
define void @tri_store(ptr %p, i64 %a) {
entry:
  %c = icmp sgt i64 %a, 5
  br i1 %c, label %then, label %exit
then:
  store i64 %a, ptr %p
  br label %exit
exit:
  ret void
}

; CHECK-LABEL: diamond_store#:
; CHECK: cmp.ge [[F:p[0-9]+]], [[T:p[0-9]+]] = r34, r35
; CHECK-DAG: ([[F]]) st8 [r33] = r35
; CHECK-DAG: ([[T]]) st8 [r32] = r34
; CHECK-NOT: br.cond
; CHECK: br.ret
define void @diamond_store(ptr %p, ptr %q, i64 %a, i64 %b) {
entry:
  %c = icmp slt i64 %a, %b
  br i1 %c, label %then, label %else
then:
  store i64 %a, ptr %p
  br label %exit
else:
  store i64 %b, ptr %q
  br label %exit
exit:
  ret void
}

; CHECK-LABEL: tri_fold#:
; CHECK: cmp.ne p{{[0-9]+}}, [[P:p[0-9]+]] = 0, r33
; CHECK: mov r8 = r34
; CHECK: ([[P]]) ld8 [[V:r[0-9]+]] = [r32]
; CHECK: ([[P]]) add r8 = [[V]], r8
; CHECK-NOT: br.cond
; CHECK: br.ret
define i64 @tri_fold(ptr %p, i64 %a, i64 %b) {
entry:
  %c = icmp eq i64 %a, 0
  br i1 %c, label %then, label %exit
then:
  %v = load i64, ptr %p
  %w = add i64 %v, %b
  br label %exit
exit:
  %r = phi i64 [ %w, %then ], [ %b, %entry ]
  ret i64 %r
}

; CHECK-LABEL: diamond_fold#:
; CHECK: fcmp.nlt [[F:p[0-9]+]], [[T:p[0-9]+]] = f8, f9
; CHECK-NEXT: ;;
; CHECK-DAG: ([[F]]) ldfd [[B:f[0-9]+]] = [r33]
; CHECK-DAG: ([[T]]) ldfd [[A:f[0-9]+]] = [r32]
; CHECK: ;;
; CHECK-NEXT: ([[F]]) fadd.d [[R:f[0-9]+]] = [[B]], f9
; CHECK-NEXT: ([[T]]) fmpy.d [[R]] = [[A]], f8
; CHECK-NEXT: ;;
; CHECK-NOT: br.cond
; CHECK: mov f8 = [[R]]
define double @diamond_fold(ptr %p, ptr %q, double %x, double %y) {
entry:
  %c = fcmp olt double %x, %y
  br i1 %c, label %then, label %else
then:
  %a = load double, ptr %p
  %am = fmul double %a, %x
  br label %exit
else:
  %b = load double, ptr %q
  %bm = fadd double %b, %y
  br label %exit
exit:
  %r = phi double [ %am, %then ], [ %bm, %else ]
  ret double %r
}
