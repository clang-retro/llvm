; Calls to printf and scanf with a constant format that needs no floating
; point go to picolibc's integer-only variants on the Z80 and the 8080.
; RUN: llc -mtriple=z80-unknown-cpm < %s | FileCheck %s
; RUN: llc -mtriple=i8080-unknown-cpm < %s | FileCheck %s

@.int = private constant [8 x i8] c"%d %ld\0A\00"
@.ll = private constant [6 x i8] c"%lld\0A\00"
@.flt = private constant [4 x i8] c"%f\0A\00"

declare i16 @printf(ptr, ...)

; CHECK-LABEL: integers:
; CHECK: call __i_printf
; CHECK: call __l_printf
; CHECK: call printf
define void @integers(double %d) {
  call i16 (ptr, ...) @printf(ptr @.int, i16 1, i32 2)
  call i16 (ptr, ...) @printf(ptr @.ll, i64 3)
  call i16 (ptr, ...) @printf(ptr @.flt, double %d)
  ret void
}
