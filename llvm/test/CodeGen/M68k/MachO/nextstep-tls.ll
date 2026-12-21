; NeXTSTEP has no thread-local storage. A thread-local variable is
; emulated: each access calls __emutls_get_address.

; RUN: llc -mtriple=m68k-next-nextstep3 < %s | FileCheck %s

@tl = thread_local global i32 0, align 4

; CHECK-LABEL: _get:
; CHECK:       ___emutls_v.tl
; CHECK:       jsr ___emutls_get_address
define i32 @get() nounwind {
  %v = load i32, ptr @tl, align 4
  ret i32 %v
}
