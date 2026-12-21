; REQUIRES: asserts
; RUN: llc -mtriple=ia64 -O2 -window-sched=force < %s | FileCheck %s
; RUN: llc -mtriple=ia64 -O2 -window-sched=force -debug-only=pipeliner \
; RUN:   < %s -o /dev/null 2>&1 | FileCheck %s --check-prefix=DEBUG

; A while loop (the exit test is a compare in the loop, not a count) ends
; with a conditional branch. Only the IA-64 expander can pipeline it (with
; br.wtop and rotating registers). The window scheduler uses the generic
; expander, which makes a counted loop (br.cloop) without a count: it must
; leave such a loop as it is.
; CHECK-LABEL: strcopy#:
; CHECK-NOT:   br.cloop
; CHECK:       br.cond.dptk
; CHECK-NOT:   br.cloop
; CHECK:       br.ret.sptk.many rp
; DEBUG:       Only the target can expand the loop!
define i64 @strcopy(ptr %d, ptr %s) {
entry:
  br label %loop
loop:
  %i = phi i64 [ 0, %entry ], [ %i.next, %loop ]
  %sp = getelementptr i8, ptr %s, i64 %i
  %c = load i8, ptr %sp
  %dp = getelementptr i8, ptr %d, i64 %i
  store i8 %c, ptr %dp
  %i.next = add i64 %i, 1
  %z = icmp ne i8 %c, 0
  br i1 %z, label %loop, label %exit
exit:
  ret i64 %i
}
