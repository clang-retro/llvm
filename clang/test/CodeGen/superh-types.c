// REQUIRES: superh-registered-target
// RUN: %clang_cc1 -triple sh4-unknown-elf -target-cpu sh4 -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple sh4eb-unknown-elf -target-cpu sh4 -emit-llvm -o - %s | FileCheck %s --check-prefix=BE
// RUN: %clang_cc1 -triple sh4-unknown-elf -target-cpu sh4 -target-feature +fpu-single-only -emit-llvm -o - %s | FileCheck %s --check-prefix=SONLY

// The GCC type layout: long long and double have an alignment of 4, and
// long double is a 64-bit double.
// CHECK: target datalayout = "e-m:e-p:32:32-i64:32-f64:32-a:0:32-n32-S32"
// BE: target datalayout = "E-m:e-p:32:32-i64:32-f64:32-a:0:32-n32-S32"

// Initialized variables come first in the output.
struct LL { char c; long long x; };
// CHECK: @sz_ll = {{.*}}global i32 12
int sz_ll = sizeof(struct LL);
// CHECK: @al_d = {{.*}}global i32 4
int al_d = _Alignof(double);

// CHECK: @c = {{.*}}global i8 0, align 1
char c;
// CHECK: @s = {{.*}}global i16 0, align 2
short s;
// CHECK: @i = {{.*}}global i32 0, align 4
int i;
// CHECK: @l = {{.*}}global i32 0, align 4
long l;
// CHECK: @ll = {{.*}}global i64 0, align 4
long long ll;
// CHECK: @p = {{.*}}global ptr null, align 4
void *p;
// CHECK: @f = {{.*}}global float 0.000000e+00, align 4
float f;
// CHECK: @d = {{.*}}global double 0.000000e+00, align 4
// SONLY: @d = {{.*}}global float 0.000000e+00, align 4
double d;
// CHECK: @ld = {{.*}}global double 0.000000e+00, align 4
// SONLY: @ld = {{.*}}global double 0.000000e+00, align 4
long double ld;
// CHECK: @w = {{.*}}global i32 0, align 4
__WCHAR_TYPE__ w;

