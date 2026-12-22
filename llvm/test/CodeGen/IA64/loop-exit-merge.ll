; RUN: llc -mtriple=ia64-unknown-linux-gnu -O2 -print-after=ia64-loop-exit-merge \
; RUN:   -filetype=null %s 2>&1 | FileCheck %s --check-prefix=IR
; RUN: llc -mtriple=ia64-unknown-linux-gnu -O2 -verify-machineinstrs < %s \
; RUN:   | FileCheck %s
; RUN: llc -mtriple=ia64-unknown-linux-gnu -O2 -ia64-loop-exit-merge=false < %s \
; RUN:   | FileCheck %s --check-prefix=OFF

; A search loop has two exits: a header and a latch that both leave the loop.
; The IA-64 loop exit merge pass makes them one block with one exit, and the
; while-loop pipeliner then makes a kernel-only loop with br.wtop. The loop
; condition is a compare and a parallel compare (cmp.ne.and) to the same
; rotating predicate.

; The latch loads the value that the header tests: the pass runs the header
; once before the loop, then merges the latch and the header.
; IR-LABEL: define {{.*}} @schr(
; IR:       if.end.first:
; IR-NEXT:    %tobool.not.first = icmp eq i8 %1, 0
; IR:       for.inc:
; IR:         %2 = load i8, ptr %incdec.ptr
; IR:         %cmp = icmp eq i32 %conv2, %conv
; IR-NEXT:    %tobool.not = icmp eq i8 %2, 0
; IR-NEXT:    %3 = freeze i1 %tobool.not
; IR-NEXT:    %exit.any = or i1 %cmp, %3
; IR-NEXT:    br i1 %exit.any, label %for.inc.exit, label %for.inc
; IR:       for.inc.exit:
; IR-NEXT:    br i1 %cmp,

; CHECK-LABEL: schr#:
; CHECK:       mov pr.rot = 0x10000
; CHECK:       chk.s.m
; CHECK:       ([[P:p[0-9]+]]) cmp.ne [[Q:p[0-9]+]], p0 =
; CHECK:       ld1.s
; CHECK:       ([[P]]) cmp.ne.and [[Q]], p0 = 0,
; CHECK:       ([[Q]]) br.wtop.sptk
; CHECK:       clrrrb
; OFF-LABEL:   schr#:
; OFF-NOT:     br.wtop
; OFF:         .endp schr#
define ptr @schr(ptr %s, i32 %c) {
entry:
  %0 = shl i32 %c, 24
  %conv2 = ashr exact i32 %0, 24
  %1 = load i8, ptr %s, align 1
  %conv9 = sext i8 %1 to i32
  %cmp10 = icmp eq i32 %conv2, %conv9
  br i1 %cmp10, label %return, label %if.end

if.end:
  %2 = phi i8 [ %3, %for.inc ], [ %1, %entry ]
  %s.addr.011 = phi ptr [ %incdec.ptr, %for.inc ], [ %s, %entry ]
  %tobool.not = icmp eq i8 %2, 0
  br i1 %tobool.not, label %return, label %for.inc

for.inc:
  %incdec.ptr = getelementptr inbounds nuw i8, ptr %s.addr.011, i64 1
  %3 = load i8, ptr %incdec.ptr, align 1
  %conv = sext i8 %3 to i32
  %cmp = icmp eq i32 %conv2, %conv
  br i1 %cmp, label %return, label %if.end

return:
  %retval.0 = phi ptr [ %s, %entry ], [ null, %if.end ], [ %incdec.ptr, %for.inc ]
  ret ptr %retval.0
}

; The latch has no load: the pass merges the header and the latch. The code
; after the loop reads the PHI of the counter: the pipeliner gives it the
; value of the last iteration.
; IR-LABEL: define {{.*}} @snlen(
; IR:       land.rhs:
; IR:         %tobool.not = icmp eq i8 %0, 0
; IR:         %exitcond.not = icmp eq i64 %n, %inc
; IR:         %exit.any = or i1 %tobool.not,
; IR-NEXT:    br i1 %exit.any, label %land.rhs.exit, label %land.rhs

; The load writes the rotating register r32, and the next iteration reads
; it as r33: the kernel has no copy.
; CHECK-LABEL: snlen#:
; CHECK:       alloc {{r[0-9]+}} = ar.pfs,0,{{[0-9]+}},0,8
; CHECK:       chk.s.m r33,
; CHECK:       cmp.ne [[Q:p[0-9]+]], p0 =
; CHECK-NEXT:  ld1.s r32 = [{{r[0-9]+}}], 1
; CHECK-NEXT:  adds
; CHECK-NEXT:  ;;
; CHECK-NEXT:  cmp.ne.and [[Q]], p0 = 0, r33
; CHECK-NEXT:  ([[Q]]) br.wtop.sptk
; The epilogue clears the rotating registers: one can hold NaT from ld1.s.
; CHECK:       adds r32 = 0, r0
; CHECK:       adds r39 = 0, r0
; CHECK:       br.ret
define i64 @snlen(ptr %s, i64 %n) {
entry:
  %cmp4.not = icmp eq i64 %n, 0
  br i1 %cmp4.not, label %while.end, label %land.rhs

land.rhs:
  %i.05 = phi i64 [ %inc, %while.body ], [ 0, %entry ]
  %arrayidx = getelementptr inbounds nuw i8, ptr %s, i64 %i.05
  %0 = load i8, ptr %arrayidx, align 1
  %tobool.not = icmp eq i8 %0, 0
  br i1 %tobool.not, label %while.end, label %while.body

while.body:
  %inc = add nuw i64 %i.05, 1
  %exitcond.not = icmp eq i64 %inc, %n
  br i1 %exitcond.not, label %while.end, label %land.rhs

while.end:
  %i.0.lcssa = phi i64 [ 0, %entry ], [ %n, %while.body ], [ %i.05, %land.rhs ]
  ret i64 %i.0.lcssa
}

; A loop that skips spaces and tabs exits in a switch, and its latch only
; goes back to the header. The pass makes the switch an "or" of two compares
; and moves the latch into the header. br.wtop puts 0 in p16, so the first
; compare is also a parallel compare (cmp.eq.or), and the kernel is one
; instruction group.
; IR-LABEL:  define ptr @skipsp(
; IR:        while.cond:
; IR:          [[C:%.*]] = load i8, ptr
; IR-NEXT:     [[E1:%.*]] = icmp eq i8 [[C]], 32
; IR-NEXT:     [[E2:%.*]] = icmp eq i8 [[C]], 9
; IR-NEXT:     [[ANY:%.*]] = or i1 [[E1]], [[E2]]
; IR-NEXT:     %incdec.ptr = getelementptr i8, ptr
; IR-NEXT:     br i1 [[ANY]], label %while.cond, label %while.end
; IR-NOT:    while.body:
; IR:        }

; CHECK-LABEL: skipsp#:
; CHECK:       mov pr.rot = 0x10000
; CHECK:       .LBB2_2:
; CHECK:       ;;
; CHECK-NEXT:  (p17) chk.s.m r33,
; CHECK-NOT:   ;;
; CHECK:       (p17) cmp.eq.or [[Q:p[0-9]+]], p0 = 32, r33
; CHECK-NEXT:  ld1.s r32 = [{{r[0-9]+}}], 1
; CHECK-NEXT:  (p17) cmp.eq.or [[Q]], p0 = 9, r33
; CHECK-NEXT:  ([[Q]]) br.wtop.sptk .LBB2_2

; OFF-LABEL:   skipsp#:
; OFF-NOT:     br.wtop
; OFF:         .endp skipsp#
define ptr @skipsp(ptr %s) {
entry:
  br label %while.cond

while.cond:
  %p = phi ptr [ %s, %entry ], [ %incdec.ptr, %while.body ]
  %c = load i8, ptr %p, align 1
  switch i8 %c, label %while.end [
    i8 32, label %while.body
    i8 9, label %while.body
  ]

while.body:
  %incdec.ptr = getelementptr inbounds nuw i8, ptr %p, i64 1
  br label %while.cond

while.end:
  ret ptr %p
}

; A strcmp loop loads in both blocks. The header loads b[i]; the latch loads
; a[i+1] and tests it. The pass runs the header once before the loop, then
; moves the header into the latch. The moved load of b reads a[i+1] when the
; loop leaves at the end of a, where its value is not used. Thus it cannot
; fault in an iteration that does not need it.
; IR-LABEL:  define i32 @scmp(
; IR:        while.body:
; IR:          [[A:%.*]] = load i8, ptr [[PA:%[a-z0-9.]+]], align 1
; IR-NEXT:     [[END:%.*]] = icmp eq i8 [[A]], 0
; IR:          [[Q:%.*]] = select i1 [[END]], ptr [[PA]], ptr [[PB:%[a-z0-9.]+]]
; IR-NEXT:     [[B:%.*]] = load i8, ptr [[Q]], align 1
; IR-NEXT:     [[NE:%.*]] = icmp ne i8 [[A]], [[B]]
; IR-NEXT:     [[F:%.*]] = freeze i1 [[NE]]
; IR-NEXT:     %exit.any = or i1 [[END]], [[F]]
; IR-NEXT:     br i1 %exit.any, label %while.body.exit, label %while.body

; The select reads the compare of the iteration before, so its predicate is
; in a rotating predicate after the stage predicates. Only the predicated
; form of a compare can write a rotating predicate: (p0).
; CHECK-LABEL: scmp#:
; CHECK:       mov pr.rot = 0x10000
; CHECK:       ([[PREV:p[0-9]+]]) mov
; CHECK:       ld1.s {{r[0-9]+}} = [{{r[0-9]+}}], 1
; CHECK:       (p0) cmp.eq [[CUR:p[0-9]+]], p0 = 0,
; CHECK:       br.wtop.sptk

; OFF-LABEL:   scmp#:
; OFF-NOT:     br.wtop
; OFF:         .endp scmp#
define i32 @scmp(ptr %a, ptr %b) {
entry:
  %0 = load i8, ptr %a, align 1
  %tobool.not12 = icmp eq i8 %0, 0
  br i1 %tobool.not12, label %while.end, label %land.rhs

land.rhs:                                         ; preds = %entry, %while.body
  %1 = phi i8 [ %3, %while.body ], [ %0, %entry ]
  %b.addr.014 = phi ptr [ %incdec.ptr4, %while.body ], [ %b, %entry ]
  %a.addr.013 = phi ptr [ %incdec.ptr, %while.body ], [ %a, %entry ]
  %2 = load i8, ptr %b.addr.014, align 1
  %cmp = icmp eq i8 %1, %2
  br i1 %cmp, label %while.body, label %while.end.loopexit

while.body:                                       ; preds = %land.rhs
  %incdec.ptr = getelementptr inbounds nuw i8, ptr %a.addr.013, i64 1
  %incdec.ptr4 = getelementptr inbounds nuw i8, ptr %b.addr.014, i64 1
  %3 = load i8, ptr %incdec.ptr, align 1
  %tobool.not = icmp eq i8 %3, 0
  br i1 %tobool.not, label %while.end.loopexit, label %land.rhs

while.end.loopexit:                               ; preds = %while.body, %land.rhs
  %b.addr.0.lcssa.ph = phi ptr [ %b.addr.014, %land.rhs ], [ %incdec.ptr4, %while.body ]
  %.lcssa.ph = phi i8 [ %1, %land.rhs ], [ 0, %while.body ]
  %4 = zext i8 %.lcssa.ph to i32
  br label %while.end

while.end:                                        ; preds = %while.end.loopexit, %entry
  %b.addr.0.lcssa = phi ptr [ %b, %entry ], [ %b.addr.0.lcssa.ph, %while.end.loopexit ]
  %.lcssa = phi i32 [ 0, %entry ], [ %4, %while.end.loopexit ]
  %5 = load i8, ptr %b.addr.0.lcssa, align 1
  %conv6 = zext i8 %5 to i32
  %sub = sub nsw i32 %.lcssa, %conv6
  ret i32 %sub
}
