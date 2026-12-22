// REQUIRES: superh-registered-target
// RUN: %clang_cc1 -triple sh5eb-unknown-elf -target-cpu sh5 -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple sh5el-unknown-elf -target-cpu sh5 -emit-llvm -o - %s | FileCheck %s --check-prefix=LE

// The SH-5 type layout (GCC sh64, 32-bit ABI): long long and double have
// an alignment of 8, and the stack is aligned to 8 bytes.
// CHECK: target datalayout = "E-m:_-p:32:32-i64:64-f64:64-a:0:32-n32-S64"
// LE: target datalayout = "e-m:_-p:32:32-i64:64-f64:64-a:0:32-n32-S64"

struct LL { char c; long long x; };
// CHECK: @sz_ll = {{.*}}global i32 16
int sz_ll = sizeof(struct LL);
struct D { char c; double x; };
// CHECK: @sz_d = {{.*}}global i32 16
int sz_d = sizeof(struct D);
// CHECK: @al_ld = {{.*}}global i32 8
int al_ld = _Alignof(long double);
// CHECK: @sz_p = {{.*}}global i32 4
int sz_p = sizeof(void *);
