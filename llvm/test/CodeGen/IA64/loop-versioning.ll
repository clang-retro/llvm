; RUN: opt -mtriple=ia64-unknown-linux-gnu -passes=ia64-loop-versioning -S %s | FileCheck %s --check-prefix=IR
; RUN: opt -mtriple=ia64-unknown-linux-gnu -passes=ia64-loop-versioning %s | llc -mtriple=ia64-unknown-linux-gnu -O2 | FileCheck %s --check-prefix=ASM
; RUN: llc -mtriple=ia64-unknown-linux-gnu -O2 < %s | FileCheck %s --check-prefix=NOVER

; A loop with pointers that can overlap gets a run-time check and a
; version with noalias metadata. The software pipeliner overlaps the
; iterations of that version (br.ctop). Without the pass, it cannot.

; IR-LABEL: define void @f(
; IR: for.body.lver.check:
; IR: %found.conflict
; IR: for.body.ph.lver.orig:
; IR: load double, ptr {{.*}} !alias.scope
; IR: store double {{.*}} !noalias

; ASM-LABEL: f#:
; ASM-DAG: br.cloop
; ASM-DAG: br.ctop
; ASM: br.ret

; NOVER-LABEL: f#:
; NOVER-NOT: br.ctop
; NOVER: br.ret

define void @f(ptr %a, ptr %b, i64 %n) {
entry:
  %cmp = icmp sgt i64 %n, 0
  br i1 %cmp, label %for.body, label %exit

for.body:
  %i = phi i64 [ 0, %entry ], [ %i.next, %for.body ]
  %pb = getelementptr inbounds double, ptr %b, i64 %i
  %v = load double, ptr %pb, align 8
  %m = fmul double %v, 2.0
  %r = fadd double %m, 1.0
  %pa = getelementptr inbounds double, ptr %a, i64 %i
  store double %r, ptr %pa, align 8
  %i.next = add nuw nsw i64 %i, 1
  %done = icmp eq i64 %i.next, %n
  br i1 %done, label %exit, label %for.body

exit:
  ret void
}

; A loop with optsize does not get two versions.
; IR-LABEL: define void @small(
; IR-NOT: lver
; IR: ret void
define void @small(ptr %a, ptr %b, i64 %n) optsize {
entry:
  %cmp = icmp sgt i64 %n, 0
  br i1 %cmp, label %for.body, label %exit

for.body:
  %i = phi i64 [ 0, %entry ], [ %i.next, %for.body ]
  %pb = getelementptr inbounds i64, ptr %b, i64 %i
  %v = load i64, ptr %pb, align 8
  %r = add i64 %v, 3
  %pa = getelementptr inbounds i64, ptr %a, i64 %i
  store i64 %r, ptr %pa, align 8
  %i.next = add nuw nsw i64 %i, 1
  %done = icmp eq i64 %i.next, %n
  br i1 %done, label %exit, label %for.body

exit:
  ret void
}
