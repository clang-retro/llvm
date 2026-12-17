// REQUIRES: superh-registered-target
// RUN: %clang_cc1 -triple sh4el-unknown-elf -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple sh4eb-unknown-elf -emit-llvm -o - %s | FileCheck %s --check-prefix=BE

// CHECK: target datalayout = "e-m:e-p:32:32-i8:8-i16:16-i32:32-i64:64-f32:32-f64:64-a:0:32-n32-S32"
// BE: target datalayout = "E-m:e-p:32:32-i8:8-i16:16-i32:32-i64:64-f32:32-f64:64-a:0:32-n32-S32"

// CHECK: @c = {{.*}}global i8 0, align 1
char c;
// CHECK: @s = {{.*}}global i16 0, align 2
short s;
// CHECK: @i = {{.*}}global i32 0, align 4
int i;
// CHECK: @l = {{.*}}global i32 0, align 4
long l;
// CHECK: @ll = {{.*}}global i64 0, align 8
long long ll;
// CHECK: @p = {{.*}}global ptr null, align 4
void *p;
// CHECK: @f = {{.*}}global float 0.000000e+00, align 4
float f;

// CHECK-LABEL: define{{.*}} i32 @add(i32 noundef %a, i32 noundef %b)
int add(int a, int b) { return a + b; }

// CHECK-LABEL: define{{.*}} float @fmul(float noundef %a, float noundef %b)
float fmul(float a, float b) { return a * b; }
