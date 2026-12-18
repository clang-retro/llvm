// REQUIRES: superh-registered-target
// RUN: %clang_cc1 -triple sh4-pc-wince5.0-gnu -target-cpu sh4 -target-feature +fpu-single -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,FPU
// RUN: %clang_cc1 -triple sh3-pc-wince5.0-gnu -target-cpu sh3 -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,NOFPU

// The Microsoft SuperH ABI of Windows CE. All aggregates are returned in
// memory and are passed in words. 64-bit integers are returned in memory.
// Variable floating-point arguments go in integer words. va_list is char *.

#include <stdarg.h>

struct S1 { char c; };
struct S8 { int a, b; };
struct F1 { float f; };

// CHECK: target datalayout = "e-m:w-p:32:32-i64:64-f64:64-a:0:32-n32-S32"

// CHECK-LABEL: define{{.*}} void @ret_s1(ptr {{.*}}sret(%struct.S1)
struct S1 ret_s1(void) { struct S1 s = {1}; return s; }

// CHECK-LABEL: define{{.*}} void @ret_f1(ptr {{.*}}sret(%struct.F1)
struct F1 ret_f1(void) { struct F1 s = {1}; return s; }

// CHECK-LABEL: define{{.*}} void @ret_ll(ptr {{.*}}sret(i64)
long long ret_ll(void) { return 1; }

// CHECK-LABEL: define{{.*}} i32 @ret_int()
int ret_int(void) { return 1; }

// FPU-LABEL: define{{.*}} float @ret_float(float noundef %f)
// NOFPU-LABEL: define{{.*}} i32 @ret_float(i32 noundef %f.coerce)
float ret_float(float f) { return f; }

// FPU-LABEL: define{{.*}} double @ret_double(double noundef %d)
// NOFPU-LABEL: define{{.*}} void @ret_double(ptr {{.*}}sret(double){{.*}}, i64 noundef %d.coerce)
double ret_double(double d) { return d; }

// CHECK-LABEL: define{{.*}} void @arg_s8([2 x i32] %s.coerce)
void arg_s8(struct S8 s) {}

// CHECK-LABEL: define{{.*}} void @arg_f1([1 x i32] %f.coerce)
void arg_f1(struct F1 f) {}

// CHECK-LABEL: define{{.*}} void @arg_ll(i64 noundef %x)
void arg_ll(long long x) {}

void vfn(int n, ...);

// The unnamed double is an i64.
// CHECK-LABEL: define{{.*}} void @call_vfn(
// CHECK: call void (i32, ...) @vfn(i32 noundef 1, i64 {{.*}}, i32 noundef 2)
void call_vfn(double d) { vfn(1, d, 2); }

// va_arg takes the next 4-byte slot.
// CHECK-LABEL: define{{.*}} i32 @va_int(
// CHECK: %argp.next = getelementptr inbounds i8, ptr %argp.cur, i32 4
int va_int(int n, ...) {
  va_list ap;
  va_start(ap, n);
  int r = va_arg(ap, int);
  va_end(ap);
  return r;
}
