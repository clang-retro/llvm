; RUN: llc -mtriple=ia64-unknown-linux-gnu -O2 -pass-remarks-analysis=pipeliner < %s -o /dev/null 2>&1 | FileCheck %s

; The two stores write to[i - 1] and to[i], and i steps by 2. IA-64 has no
; register + offset address, so to[i - 1] uses "adds r = -1, r". The
; target gives the pipeliner the same base and the offsets -1 and 0. Then
; the pipeliner knows that the stores of two iterations do not overlap,
; and the interval is 2 cycles, not 3. The scope metadata is as loop
; versioning makes it (from swab in picolibc): the loads and the stores do
; not alias.

; CHECK: Schedule found with Initiation Interval: 2

define void @swab(ptr %b1, ptr %b2, i64 %length) {
entry:
  %cmp19 = icmp sgt i64 %length, 1
  br i1 %cmp19, label %for.body.lver.check, label %for.end

for.body.lver.check:                              ; preds = %entry
  %0 = and i64 %length, 9223372036854775806
  %scevgep = getelementptr i8, ptr %b2, i64 %0
  %scevgep21 = getelementptr i8, ptr %b1, i64 %0
  %bound0 = icmp ult ptr %b2, %scevgep21
  %bound1 = icmp ult ptr %b1, %scevgep
  %found.conflict = and i1 %bound0, %bound1
  br i1 %found.conflict, label %for.body.lver.orig, label %for.body

for.body.lver.orig:                               ; preds = %for.body.lver.check, %for.body.lver.orig
  %ptr.020.lver.orig = phi i64 [ %add.lver.orig, %for.body.lver.orig ], [ 1, %for.body.lver.check ]
  %arrayidx.lver.orig = getelementptr inbounds nuw i8, ptr %b1, i64 %ptr.020.lver.orig
  %1 = load i8, ptr %arrayidx.lver.orig, align 1
  %sub.lver.orig = add nsw i64 %ptr.020.lver.orig, -1
  %arrayidx1.lver.orig = getelementptr inbounds i8, ptr %b1, i64 %sub.lver.orig
  %2 = load i8, ptr %arrayidx1.lver.orig, align 1
  %arrayidx3.lver.orig = getelementptr inbounds i8, ptr %b2, i64 %sub.lver.orig
  store i8 %1, ptr %arrayidx3.lver.orig, align 1
  %arrayidx4.lver.orig = getelementptr inbounds nuw i8, ptr %b2, i64 %ptr.020.lver.orig
  store i8 %2, ptr %arrayidx4.lver.orig, align 1
  %add.lver.orig = add nuw nsw i64 %ptr.020.lver.orig, 2
  %cmp.lver.orig = icmp slt i64 %add.lver.orig, %length
  br i1 %cmp.lver.orig, label %for.body.lver.orig, label %for.end

for.body:                                         ; preds = %for.body.lver.check, %for.body
  %ptr.020 = phi i64 [ %add, %for.body ], [ 1, %for.body.lver.check ]
  %arrayidx = getelementptr inbounds nuw i8, ptr %b1, i64 %ptr.020
  %3 = load i8, ptr %arrayidx, align 1, !alias.scope !13
  %sub = add nsw i64 %ptr.020, -1
  %arrayidx1 = getelementptr inbounds i8, ptr %b1, i64 %sub
  %4 = load i8, ptr %arrayidx1, align 1, !alias.scope !13
  %arrayidx3 = getelementptr inbounds i8, ptr %b2, i64 %sub
  store i8 %3, ptr %arrayidx3, align 1, !alias.scope !16, !noalias !13
  %arrayidx4 = getelementptr inbounds nuw i8, ptr %b2, i64 %ptr.020
  store i8 %4, ptr %arrayidx4, align 1, !alias.scope !16, !noalias !13
  %add = add nuw nsw i64 %ptr.020, 2
  %cmp = icmp slt i64 %add, %length
  br i1 %cmp, label %for.body, label %for.end

for.end:                                          ; preds = %for.body, %for.body.lver.orig, %entry
  %ptr.0.lcssa = phi i64 [ 1, %entry ], [ %add.lver.orig, %for.body.lver.orig ], [ %add, %for.body ]
  %cmp5 = icmp eq i64 %ptr.0.lcssa, %length
  br i1 %cmp5, label %if.then, label %if.end

if.then:                                          ; preds = %for.end
  %5 = getelementptr i8, ptr %b2, i64 %length
  %arrayidx7 = getelementptr i8, ptr %5, i64 -1
  store i8 0, ptr %arrayidx7, align 1
  br label %if.end

if.end:                                           ; preds = %if.then, %for.end
  ret void
}

!13 = !{!14}
!14 = distinct !{!14, !15}
!15 = distinct !{!15, i1 false, !"LVerDomain"}
!16 = !{!17}
!17 = distinct !{!17, !15}
