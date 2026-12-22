; RUN: not llc -mtriple=sh5eb-unknown-elf -mcpu=sh5 %s -o - 2>&1 | FileCheck %s --check-prefix=ERR

; GCC passes 64-bit integers, structures and variable arguments through
; the SHcompact call trampolines of libgcc. These cases are not supported
; yet. They cause an error, not wrong code.
; ERR: error: {{.*}} in function arg64 {{.*}}: SH-5 SHcompact: a 64-bit integer or double argument in general registers is not supported yet
define i32 @arg64(i64 %x) {
  %t = trunc i64 %x to i32
  ret i32 %t
}

; ERR: error: {{.*}} in function ret64 {{.*}}: SH-5 SHcompact: a 64-bit result in general registers is not supported yet
define i64 @ret64(i32 %x) {
  %e = sext i32 %x to i64
  ret i64 %e
}

; ERR: error: {{.*}} in function byval {{.*}}: SH-5 SHcompact: a structure argument is not supported yet
define i32 @byval(ptr byval([4 x i32]) %p) {
  %v = load i32, ptr %p
  ret i32 %v
}

; ERR: error: {{.*}} in function vararg {{.*}}: SH-5 SHcompact: a call with variable arguments is not supported yet
define i32 @vararg(i32 %n, ...) {
  ret i32 %n
}

; Seven doubles: the seventh has no FPU register, so GCC passes it in a
; general register through the trampoline.
; ERR: error: {{.*}} in function sevend {{.*}}: SH-5 SHcompact: a double argument in general registers is not supported yet
declare void @d7(double, double, double, double, double, double, double)
define void @sevend() {
  call void @d7(double 1.0, double 2.0, double 3.0, double 4.0, double 5.0,
                double 6.0, double 7.0)
  ret void
}
