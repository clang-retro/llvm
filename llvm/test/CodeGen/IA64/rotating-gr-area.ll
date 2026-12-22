; RUN: llc -mtriple=ia64-unknown-linux-gnu -O2 -verify-machineinstrs < %s | FileCheck %s

; Each br.ctop renames all of the rotating area of the function, also the
; registers that only a later loop uses. The first loop uses r32-r35, and
; the second loop uses r32-r37. The arguments n (r34) and out (r36) are
; used after the two loops, so they must go to other registers at entry.

; CHECK-LABEL: cp#:
; CHECK:       alloc {{r[0-9]+}} = ar.pfs,0,{{[0-9]+}},0,8
; CHECK-DAG:   mov [[N:r[0-9]+]] = r34
; CHECK-DAG:   mov [[OUT:r[0-9]+]] = r36
; CHECK:       (p17) xor r32 =
; CHECK:       br.ctop.sptk
; CHECK:       clrrrb
; CHECK:       (p17) add r32 = r37, r35
; CHECK:       br.ctop.sptk
; CHECK:       clrrrb
; CHECK:       add [[SUM:r[0-9]+]] = {{r[0-9]+}}, [[N]]
; CHECK:       st8 [[[OUT]]] = [[SUM]]

define void @cp(ptr noalias nofree noundef captures(none) %d, ptr noalias nofree noundef readonly captures(none) %s, i64 noundef %n, i64 noundef %k, ptr nofree noundef writeonly captures(none) %out) {
entry:
  %cmp29 = icmp sgt i64 %n, 0
  br i1 %cmp29, label %for.body, label %for.cond4.preheader

for.cond4.preheader:                              ; preds = %for.body, %entry
  %cmp531 = icmp sgt i64 %k, 0
  br i1 %cmp531, label %for.body8, label %for.cond.cleanup7

for.body:                                         ; preds = %entry, %for.body
  %i.030 = phi i64 [ %inc, %for.body ], [ 0, %entry ]
  %arrayidx = getelementptr inbounds nuw i8, ptr %s, i64 %i.030
  %0 = load i8, ptr %arrayidx, align 1
  %1 = xor i8 %0, 5
  %arrayidx2 = getelementptr inbounds nuw i8, ptr %d, i64 %i.030
  store i8 %1, ptr %arrayidx2, align 1
  %inc = add nuw nsw i64 %i.030, 1
  %exitcond.not = icmp eq i64 %inc, %n
  br i1 %exitcond.not, label %for.cond4.preheader, label %for.body

for.cond.cleanup7:                                ; preds = %for.body8, %for.cond4.preheader
  %add18 = add nsw i64 %k, %n
  store i64 %add18, ptr %out, align 8
  ret void

for.body8:                                        ; preds = %for.cond4.preheader, %for.body8
  %i3.032 = phi i64 [ %add, %for.body8 ], [ 0, %for.cond4.preheader ]
  %add = add nuw nsw i64 %i3.032, 1
  %arrayidx9 = getelementptr inbounds nuw i8, ptr %s, i64 %add
  %2 = load i8, ptr %arrayidx9, align 1
  %arrayidx11 = getelementptr inbounds nuw i8, ptr %d, i64 %i3.032
  %3 = load i8, ptr %arrayidx11, align 1
  %add13 = add i8 %3, %2
  store i8 %add13, ptr %arrayidx11, align 1
  %exitcond33.not = icmp eq i64 %add, %k
  br i1 %exitcond33.not, label %for.cond.cleanup7, label %for.body8
}
