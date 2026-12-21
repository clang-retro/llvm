; RUN: llc -mtriple=alpha-pc-windows4.0-gnu -mcpu=ev4 -exception-model=dwarf < %s | FileCheck %s

; The prologue has the CFI directives of the frame and of the saved
; registers. A landing pad gets the exception pointer in a0 and the
; selector in a1. Thus the call to @use needs no moves: a0 and a1 are its
; first two arguments. s0 keeps the exception pointer for _Unwind_Resume.

declare void @may_throw()
declare i32 @__gxx_personality_v0(...)
declare void @use(ptr, i32)

; CHECK-LABEL: f:
; CHECK: .cfi_startproc
; CHECK-NEXT: .cfi_personality 0, __gxx_personality_v0
; CHECK: lda sp, -16(sp)
; CHECK-NEXT: .cfi_def_cfa_offset 16
; CHECK-NEXT: stq ra, 8(sp)
; CHECK-NEXT: stq s0, 0(sp)
; CHECK-NEXT: .cfi_offset ra, -8
; CHECK-NEXT: .cfi_offset s0, -16
; CHECK: bsr ra, may_throw
; CHECK: .Ltmp2:
; CHECK-NEXT: bis a0, a0, s0
; CHECK-NEXT: bsr ra, use
; CHECK: bsr ra, _Unwind_Resume
; CHECK: .cfi_endproc
define void @f() personality ptr @__gxx_personality_v0 {
entry:
  invoke void @may_throw() to label %ok unwind label %lp
ok:
  ret void
lp:
  %e = landingpad { ptr, i32 } cleanup
  %p = extractvalue { ptr, i32 } %e, 0
  %s = extractvalue { ptr, i32 } %e, 1
  call void @use(ptr %p, i32 %s)
  resume { ptr, i32 } %e
}

; With a frame pointer, the CFA follows fp.
; CHECK-LABEL: g:
; CHECK: .cfi_def_cfa_offset 16
; CHECK: bis sp, sp, fp
; CHECK-NEXT: .cfi_def_cfa_register fp
define void @g(i64 %n) uwtable {
  %a = alloca i8, i64 %n
  call void @use(ptr %a, i32 0)
  ret void
}
