; RUN: llc -mtriple=alpha-pc-windows4.0-gnu -verify-machineinstrs < %s | FileCheck %s
; RUN: not --crash llc -mtriple=alpha-pc-windows-msvc < %s 2>&1 \
; RUN:   | FileCheck %s --check-prefix=NATIVE

; Thread-local variables use emulated TLS: the address comes from
; __emutls_get_address with the control variable __emutls_v.<name>. The
; Windows NT 4.0 and earlier targets use emulated TLS by default. There is
; no native TLS model yet.

@counter = thread_local global i32 0

define i32 @get() {
; CHECK-LABEL: get:
; CHECK:       __emutls_v.counter
; CHECK:       bsr ra, __emutls_get_address
; CHECK:       ldl v0, 0(v0)
  %v = load i32, ptr @counter
  ret i32 %v
}

; CHECK: __emutls_v.counter:

; NATIVE: Alpha: thread-local variables need -femulated-tls
