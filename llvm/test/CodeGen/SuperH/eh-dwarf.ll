; RUN: llc -mtriple=sh4-pc-wince5.0-gnu -mcpu=sh4 -exception-model=dwarf < %s | FileCheck %s

; A landing pad gets the exception pointer in r4 and the selector in r5.
; Thus the call to @use needs no moves: r4 and r5 are its first two
; arguments. The prologue has the CFI directives of the return address.

declare void @may_throw()
declare i32 @__gxx_personality_v0(...)
declare void @use(ptr, i32)

; CHECK-LABEL: f:
; CHECK: .cfi_startproc
; CHECK: .cfi_personality 0, __gxx_personality_v0
; CHECK: sts.l pr,@-r15
; CHECK-NEXT: .cfi_def_cfa_offset 4
; CHECK-NEXT: .cfi_offset pr, -4
; CHECK: %lp
; CHECK-NEXT: .Ltmp2:
; CHECK-NEXT: mov.l .LCPI0_1,r0
; CHECK-NEXT: jsr @r0
; CHECK: .cfi_endproc
define void @f() personality ptr @__gxx_personality_v0 {
entry:
  invoke void @may_throw() to label %ok unwind label %lp
ok:
  ret void
lp:
  %e = landingpad { ptr, i32 } catch ptr null
  %p = extractvalue { ptr, i32 } %e, 0
  %s = extractvalue { ptr, i32 } %e, 1
  call void @use(ptr %p, i32 %s)
  ret void
}
