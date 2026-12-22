; On the systems whose C library is the clang-retro picolibc, calls to printf
; and scanf with a constant format that needs no floating point go to the
; integer-only variants. Other systems keep the full functions.
; RUN: llc -mtriple=m68k-amigaos < %s | FileCheck %s
; RUN: llc -mtriple=m68k-atari-tos < %s | FileCheck %s
; RUN: llc -mtriple=m68k-cdi < %s | FileCheck %s
; RUN: llc -mtriple=m68k-apple-macos < %s | FileCheck %s
; RUN: llc -mtriple=m68k-next-nextstep < %s | FileCheck %s
; RUN: llc -mtriple=m68k-linux-gnu < %s | FileCheck %s --check-prefix=FULL

@.int = private constant [8 x i8] c"%d %ld\0A\00"
@.ll = private constant [6 x i8] c"%lld\0A\00"
@.flt = private constant [4 x i8] c"%f\0A\00"
@.set = private constant [9 x i8] c"%[^]]%ld\00"

declare i32 @printf(ptr, ...)
declare i32 @sscanf(ptr, ptr, ...)

; CHECK-LABEL: integers:
; CHECK: __i_printf
; CHECK: __l_printf
; CHECK: __i_sscanf
; FULL-LABEL: integers:
; FULL-NOT: __i_
; FULL-NOT: __l_
define void @integers(ptr %s, ptr %p) {
  call i32 (ptr, ...) @printf(ptr @.int, i32 1, i32 2)
  call i32 (ptr, ...) @printf(ptr @.ll, i64 3)
  call i32 (ptr, ptr, ...) @sscanf(ptr %s, ptr @.set, ptr %p, ptr %p)
  ret void
}

; CHECK-LABEL: floats:
; CHECK-NOT: __i_
; CHECK: printf
define void @floats(double %d) {
  call i32 (ptr, ...) @printf(ptr @.flt, double %d)
  ret void
}
