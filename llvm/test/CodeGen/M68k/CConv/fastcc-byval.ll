; RUN: llc -mtriple=m68k-unknown-amigaos -mcpu=M68020 -verify-machineinstrs < %s | FileCheck %s

; A fastcc byval argument goes on the stack, as in the C convention: the
; caller copies the record into the argument area, and the callee reads and
; changes that copy. The byval pointer must not go in a register, because
; then the callee changes the memory of the caller (issue 183).

%struct.big = type { [10 x i32] }

; The callee reads the record from its argument area, not through A0.
define internal fastcc i32 @callee(ptr byval(%struct.big) align 2 %s, i32 %k) noinline {
; CHECK-LABEL: callee:
; CHECK-NOT: (%a0)
; CHECK: rts
  %p = getelementptr inbounds i8, ptr %s, i32 8
  %v = load i32, ptr %p, align 2
  %w = add i32 %v, %k
  store i32 %w, ptr %p, align 2
  ret i32 %w
}

; The caller copies all 40 bytes to the stack. The record pointer is not
; the first register argument.
define i32 @caller(ptr %g) {
; CHECK-LABEL: caller:
; CHECK:      move.l (36,%a0), (36,%sp)
; CHECK:      move.l (%a0), (%sp)
; CHECK-NOT:  move.l %{{.*}}, %a0
; CHECK:      jsr callee
  %r = call fastcc i32 @callee(ptr byval(%struct.big) align 2 %g, i32 3)
  ret i32 %r
}
