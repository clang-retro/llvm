; While loops (the trip count is not known before the loop) become
; kernel-only loops with br.wtop. The stages before the last one are
; speculative: their loads are ld.s, and chk.s checks a value before the
; last stage reads it.
; RUN: llc -mtriple=ia64-unknown-linux-gnu -O2 -verify-machineinstrs < %s \
; RUN:   | FileCheck %s
; RUN: llc -mtriple=ia64-unknown-linux-gnu -O2 -verify-machineinstrs \
; RUN:   -ia64-pipeline-while-loops=false < %s | FileCheck %s --check-prefix=OFF
; RUN: llc -mtriple=ia64-unknown-linux-gnu -O2 -verify-machineinstrs \
; RUN:   -ia64-while-recovery-test < %s | FileCheck %s --check-prefix=TEST

; Three stages: the address (stage 0), the load (stage 1, speculative) and
; the compare (stage 2, under p18). The compare writes p17. ar.ec = 2. The
; load writes the rotating register r32, and the next iteration reads it as
; r33.
; CHECK-LABEL: slen#:
; CHECK:       mov [[EC:r[0-9]+]] = 2
; CHECK:       mov ar.ec = [[EC]]
; CHECK-NEXT:  mov pr.rot = 0x10000
; CHECK:       .LBB0_2:
; CHECK:       ;;
; CHECK-NEXT:  (p18) chk.s.m r33, .LBB0_6
; CHECK:       (p18) cmp.ne p17, p0 = 0, r33
; CHECK-NEXT:  ld1.s r32 = [[[P:r[0-9]+]]]
; CHECK-NEXT:  adds [[P]] = 1, [[P]]
; CHECK-NEXT:  (p17) br.wtop.sptk .LBB0_2
; CHECK:       clrrrb
; The recovery code: it goes back two steps, then runs the body with a
; plain load.
; CHECK:       .LBB0_6:
; CHECK:       adds [[P]] = -2, [[P]]
; CHECK:       clrrrb
; CHECK:       ld1 {{r[0-9]+}} = [[[P]]]
; CHECK:       br.cond.dptk .LBB0_1
; CHECK:       mov pr = {{r[0-9]+}}, 0x10000

; OFF-NOT:     br.wtop
; OFF-NOT:     ld1.s

; TEST-LABEL:  slen#:
; TEST:        ld8.s [[NAT:r[0-9]+]] = [r0]
; TEST:        chk.s.m [[NAT]], .LBB0_6

define i64 @slen(ptr %s) {
entry:
  br label %while.cond

while.cond:
  %p.0 = phi ptr [ %s, %entry ], [ %incdec.ptr, %while.cond ]
  %0 = load i8, ptr %p.0, align 1
  %tobool.not = icmp eq i8 %0, 0
  %incdec.ptr = getelementptr inbounds nuw i8, ptr %p.0, i64 1
  br i1 %tobool.not, label %while.end, label %while.cond

while.end:
  %sub.ptr.lhs.cast = ptrtoint ptr %p.0 to i64
  %sub.ptr.rhs.cast = ptrtoint ptr %s to i64
  %sub.ptr.sub = sub i64 %sub.ptr.lhs.cast, %sub.ptr.rhs.cast
  ret i64 %sub.ptr.sub
}

; The last value of the pointer after the loop: two steps before the value
; in the register.
; CHECK-LABEL: find#:
; CHECK:       ld8.s
; CHECK:       (p17) br.wtop.sptk
; CHECK:       ;;
; CHECK-NEXT:  adds r8 = -16, r8

define ptr @find(ptr %p, i64 %k) {
entry:
  br label %while.cond

while.cond:
  %p.addr.0 = phi ptr [ %p, %entry ], [ %incdec.ptr, %while.cond ]
  %0 = load i64, ptr %p.addr.0, align 8
  %cmp.not = icmp eq i64 %0, %k
  %incdec.ptr = getelementptr inbounds nuw i8, ptr %p.addr.0, i64 8
  br i1 %cmp.not, label %while.end, label %while.cond

while.end:
  ret ptr %p.addr.0
}

; The loop condition is not in the last stage: no br.wtop.
; CHECK-LABEL: lsum#:
; CHECK-NOT:   br.wtop
; CHECK:       .endp lsum#

define i64 @lsum(ptr %p) {
entry:
  %tobool.not4 = icmp eq ptr %p, null
  br i1 %tobool.not4, label %while.end, label %while.body

while.body:
  %s.06 = phi i64 [ %add, %while.body ], [ 0, %entry ]
  %p.addr.05 = phi ptr [ %1, %while.body ], [ %p, %entry ]
  %v = getelementptr inbounds nuw i8, ptr %p.addr.05, i64 8
  %0 = load i64, ptr %v, align 8
  %add = add nsw i64 %0, %s.06
  %1 = load ptr, ptr %p.addr.05, align 8
  %tobool.not = icmp eq ptr %1, null
  br i1 %tobool.not, label %while.end, label %while.body

while.end:
  %s.0.lcssa = phi i64 [ 0, %entry ], [ %add, %while.body ]
  ret i64 %s.0.lcssa
}
