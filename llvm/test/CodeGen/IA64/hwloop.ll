; RUN: llc -mtriple=ia64 < %s | FileCheck %s
; RUN: llc -mtriple=ia64 -filetype=obj < %s -o %t.o
; RUN: llvm-readelf -x .text %t.o | FileCheck %s --check-prefix=OBJ

; An innermost counted loop keeps its count in ar.lc and closes with
; br.cloop. ar.lc is preserved across calls, so the function copies ar.lc at
; its entry and writes it back before the return.

; CHECK-LABEL: fill#:
; CHECK:       mov [[SAVED:r[0-9]+]] = ar.lc
; The count minus one is ready in the group of the branch before the loop.
; CHECK:       adds [[N1:r[0-9]+]] = -1, r33
; CHECK-NEXT:  (p6) br.cond.dpnt
; CHECK:       ;;
; CHECK-NEXT:  mov ar.lc = [[N1]]
; The write of ar.lc before the loop needs a stop before br.cloop. The stop
; goes at the top of the loop, so each iteration is one instruction group:
; the taken br.cloop ends the group.
; CHECK:       .LBB0_2:
; CHECK-NEXT:  // =>This Inner Loop Header
; CHECK-NEXT:  ;;
; The store adds 8 to its address (post-increment), so the loop needs no add.
; CHECK-NEXT:  st8 [r32] = r34, 8
; CHECK-NEXT:  br.cloop.sptk .LBB0_2
; CHECK:       mov ar.lc = [[SAVED]]
; CHECK:       br.ret.sptk.many rp

; br.cloop is only allowed in slot 2: the bundle at 0x30 is MIB (0x11) with
; br.cloop (B2, btype 5) in its last slot.
; OBJ: 0x00000030 11408840 98150000 000200a0 00000040
define void @fill(ptr %p, i64 %n, i64 %v) {
entry:
  %c = icmp sgt i64 %n, 0
  br i1 %c, label %loop, label %exit
loop:
  %i = phi i64 [0, %entry], [%i1, %loop]
  %a = getelementptr i64, ptr %p, i64 %i
  store i64 %v, ptr %a
  %i1 = add i64 %i, 1
  %d = icmp eq i64 %i1, %n
  br i1 %d, label %exit, label %loop
exit:
  ret void
}

; Only the inner loop of a nest uses ar.lc.
; CHECK-LABEL: nest#:
; CHECK:       br.cloop.sptk
; CHECK-NOT:   br.cloop
; CHECK:       .endp nest#
define void @nest(ptr %p, i64 %n) {
entry:
  br label %outer
outer:
  %j = phi i64 [0, %entry], [%j1, %olatch]
  br label %inner
inner:
  %i = phi i64 [0, %outer], [%i1, %inner]
  %a = getelementptr i64, ptr %p, i64 %i
  store i64 %j, ptr %a
  %i1 = add i64 %i, 1
  %d = icmp eq i64 %i1, 64
  br i1 %d, label %olatch, label %inner
olatch:
  %j1 = add i64 %j, 1
  %e = icmp eq i64 %j1, %n
  br i1 %e, label %exit, label %outer
exit:
  ret void
}

; A loop with a call to a function that returns twice does not use ar.lc.
; CHECK-LABEL: twice#:
; CHECK-NOT:   ar.lc
; CHECK:       .endp twice#
declare i32 @setjmp(ptr) returns_twice
define void @twice(ptr %env, i64 %n) {
entry:
  br label %loop
loop:
  %i = phi i64 [0, %entry], [%i1, %loop]
  %r = call i32 @setjmp(ptr %env)
  %i1 = add i64 %i, 1
  %d = icmp eq i64 %i1, %n
  br i1 %d, label %exit, label %loop
exit:
  ret void
}
