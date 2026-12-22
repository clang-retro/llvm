; RUN: not llc -mtriple=sh5eb-unknown-elf -mattr=+shmedia -o /dev/null < %s 2>&1 | FileCheck %s

; SHmedia code generation does not do floating-point values, structures
; passed by value and functions with variable arguments yet. llc reports
; an error and does not make wrong code.

; CHECK: error: {{.*}}floatarg
define i32 @floatarg(float %f) {
  ret i32 0
}

; CHECK: error: {{.*}}byvalarg
define i32 @byvalarg(ptr byval([12 x i8]) %s) {
  ret i32 0
}

; CHECK: error: {{.*}}vararg
define i32 @vararg(i32 %a, ...) {
  ret i32 0
}
