; RUN: llc -mtriple=m68k-unknown-amigaos -verify-machineinstrs < %s | FileCheck %s

; A fastcc return value that does not fit in registers is returned through a
; hidden struct-return pointer. The caller and the callee must agree on the
; register for that pointer. The pointer is in A0 on both sides.

define internal fastcc { i32, i32, i1 } @f(i32 %a, i32 %b) noinline {
; CHECK-LABEL: f:
; CHECK:      move.l %d1, (4,%a0)
; CHECK-NEXT: move.l %d0, (%a0)
; CHECK-NEXT: move.b #1, (8,%a0)
  %x = insertvalue { i32, i32, i1 } zeroinitializer, i32 %a, 0
  %y = insertvalue { i32, i32, i1 } %x, i32 %b, 1
  %z = insertvalue { i32, i32, i1 } %y, i1 true, 2
  ret { i32, i32, i1 } %z
}

define { i32, i32, i8 } @g(i32 %a, i32 %b) {
; CHECK-LABEL: g:
; CHECK:      lea (2,%sp), %a0
; CHECK-NEXT: move.l (24,%sp), %d0
; CHECK-NEXT: move.l (28,%sp), %d1
; CHECK-NEXT: jsr f
  %r = call fastcc { i32, i32, i1 } @f(i32 %a, i32 %b)
  %r0 = extractvalue { i32, i32, i1 } %r, 0
  %r1 = extractvalue { i32, i32, i1 } %r, 1
  %r2 = extractvalue { i32, i32, i1 } %r, 2
  %e = zext i1 %r2 to i8
  %o0 = insertvalue { i32, i32, i8 } undef, i32 %r0, 0
  %o1 = insertvalue { i32, i32, i8 } %o0, i32 %r1, 1
  %o2 = insertvalue { i32, i32, i8 } %o1, i8 %e, 2
  ret { i32, i32, i8 } %o2
}
