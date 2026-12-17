; RUN: llc -mtriple=ia64 -O2 < %s | FileCheck %s
; RUN: llc -mtriple=ia64 -O2 -filetype=obj < %s -o /dev/null

; llvm.prefetch becomes lfetch. A write prefetch uses .excl. The locality
; 3, 2, 1, 0 gives no hint, .nt1, .nt2 and .nta. An instruction prefetch
; has no IA-64 instruction and is removed.

declare void @llvm.prefetch.p0(ptr, i32, i32, i32)

; CHECK-LABEL: read#:
; CHECK-DAG: lfetch [r32]
; CHECK-DAG: lfetch.nt1 [r33]
; CHECK-DAG: lfetch.nt2 [r34]
; CHECK-DAG: lfetch.nta [r35]
define void @read(ptr %a, ptr %b, ptr %c, ptr %d) {
  call void @llvm.prefetch.p0(ptr %a, i32 0, i32 3, i32 1)
  call void @llvm.prefetch.p0(ptr %b, i32 0, i32 2, i32 1)
  call void @llvm.prefetch.p0(ptr %c, i32 0, i32 1, i32 1)
  call void @llvm.prefetch.p0(ptr %d, i32 0, i32 0, i32 1)
  ret void
}

; CHECK-LABEL: write#:
; CHECK-DAG: lfetch.excl [r32]
; CHECK-DAG: lfetch.excl.nt1 [r33]
; CHECK-DAG: lfetch.excl.nt2 [r34]
; CHECK-DAG: lfetch.excl.nta [r35]
define void @write(ptr %a, ptr %b, ptr %c, ptr %d) {
  call void @llvm.prefetch.p0(ptr %a, i32 1, i32 3, i32 1)
  call void @llvm.prefetch.p0(ptr %b, i32 1, i32 2, i32 1)
  call void @llvm.prefetch.p0(ptr %c, i32 1, i32 1, i32 1)
  call void @llvm.prefetch.p0(ptr %d, i32 1, i32 0, i32 1)
  ret void
}

; CHECK-LABEL: icache#:
; CHECK-NOT: lfetch
; CHECK: br.ret
define void @icache(ptr %a) {
  call void @llvm.prefetch.p0(ptr %a, i32 0, i32 3, i32 0)
  ret void
}

; With -ia64-loop-prefetch, a strided loop prefetches its data some
; iterations ahead.
; RUN: llc -mtriple=ia64 -O2 -ia64-loop-prefetch < %s | FileCheck %s --check-prefix=LOOP
; LOOP-LABEL: copy#:
; LOOP-DAG: lfetch [
; LOOP-DAG: lfetch.excl [
; LOOP: br.cloop
define void @copy(ptr noalias %d, ptr noalias %s, i64 %n) {
entry:
  %c = icmp sgt i64 %n, 0
  br i1 %c, label %loop, label %exit
loop:
  %i = phi i64 [ 0, %entry ], [ %i1, %loop ]
  %ps = getelementptr inbounds double, ptr %s, i64 %i
  %v = load double, ptr %ps
  %pd = getelementptr inbounds double, ptr %d, i64 %i
  store double %v, ptr %pd
  %i1 = add nuw nsw i64 %i, 1
  %e = icmp eq i64 %i1, %n
  br i1 %e, label %exit, label %loop
exit:
  ret void
}
