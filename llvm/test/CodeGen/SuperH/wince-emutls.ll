; RUN: llc -mtriple=sh4-pc-wince5.0-gnu < %s | FileCheck %s

; Windows CE uses emulated TLS: the address of a thread-local variable comes
; from __emutls_get_address.

@v = thread_local global i32 1

define i32 @get() {
; CHECK-LABEL: get:
; CHECK: .long __emutls_v.v
; CHECK: .long __emutls_get_address
  %x = load i32, ptr @v
  ret i32 %x
}
