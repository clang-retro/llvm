// REQUIRES: superh-registered-target
// RUN: %clang_cc1 -triple sh4-unknown-elf -target-cpu sh4 -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,FPU
// RUN: %clang_cc1 -triple sh4-unknown-elf -target-cpu sh4 -emit-llvm -o - %s | FileCheck %s --check-prefix=VALIST
// VALIST: %struct.__va_list_tag = type { ptr, ptr, ptr, ptr, ptr }
// RUN: %clang_cc1 -triple sh4-unknown-elf -target-cpu sh3 -emit-llvm -o - %s | FileCheck %s --check-prefixes=CHECK,NOFPU

// The GCC SH ABI. A struct of 1, 2, 4 or 8 bytes with a size alignment
// (at most 4) is an integer. A struct with one float or double member is
// that type when there is an FPU. Other structs go in memory when they
// are returned, and as words when they are passed.

struct S1 { char c; };
struct S3 { char a, b, c; };
struct S8 { int a, b; };
struct S12 { int a, b, c; };
struct S20 { int a[5]; };
struct F1 { float f; };
struct D1 { double d; };

// CHECK-LABEL: define{{.*}} i8 @r1()
struct S1 r1(void) { struct S1 s = {1}; return s; }
// CHECK-LABEL: define{{.*}} void @r3(ptr {{.*}}sret(%struct.S3)
struct S3 r3(void) { struct S3 s = {1, 2, 3}; return s; }
// CHECK-LABEL: define{{.*}} i64 @r8()
struct S8 r8(void) { struct S8 s = {1, 2}; return s; }
// CHECK-LABEL: define{{.*}} void @r12(ptr {{.*}}sret(%struct.S12)
struct S12 r12(void) { struct S12 s = {1, 2, 3}; return s; }
// FPU-LABEL: define{{.*}} float @rf1()
// NOFPU-LABEL: define{{.*}} i32 @rf1()
struct F1 rf1(void) { struct F1 s = {1}; return s; }
// FPU-LABEL: define{{.*}} double @rd1()
// NOFPU-LABEL: define{{.*}} i64 @rd1()
struct D1 rd1(void) { struct D1 s = {1}; return s; }
// FPU-LABEL: define{{.*}} { float, float } @rcf()
// NOFPU-LABEL: define{{.*}} i64 @rcf()
_Complex float rcf(void) { return 0; }
// FPU-LABEL: define{{.*}} { double, double } @rcd()
// NOFPU-LABEL: define{{.*}} { double, double } @rcd()
_Complex double rcd(void) { return 0; }
// GCC returns a 16-byte complex value in r0 to r3, not in memory.
// CHECK-LABEL: define{{.*}} { i64, i64 } @rcll()
_Complex long long rcll(void) { return 0; }

// CHECK-LABEL: define{{.*}} void @a12([3 x i32]
void a12(struct S12 s) {}
// FPU-LABEL: define{{.*}} void @a20(ptr noundef byval(%struct.S20) align 4
// NOFPU-LABEL: define{{.*}} void @a20([5 x i32]
void a20(struct S20 s) {}
// CHECK-LABEL: define{{.*}} void @ac(i8 noundef signext %a, i16 noundef signext %b, i8 noundef zeroext %c)
void ac(char a, short b, unsigned char c) {}

// With an FPU, va_list is the GCC structure of five pointers.
// FPU-LABEL: define{{.*}} double @vad(
// FPU: alloca %struct.__va_list_tag, align 4
// NOFPU-LABEL: define{{.*}} double @vad(
// NOFPU: alloca ptr, align 4
double vad(int n, ...) {
  __builtin_va_list ap;
  __builtin_va_start(ap, n);
  double d = __builtin_va_arg(ap, double);
  __builtin_va_end(ap);
  return d;
}

// Before the SH-4, a value of more than 4 bytes on the stack ends the
// integer save area. The SH-4 and the SH-2A keep it, as in GCC.
// RUN: %clang_cc1 -triple sheb-unknown-elf -target-cpu sh3e -emit-llvm -o - %s | FileCheck %s --check-prefix=PRESH4
// RUN: %clang_cc1 -triple sheb-unknown-elf -target-cpu sh2a -emit-llvm -o - %s | FileCheck %s --check-prefix=SH4STACK
// RUN: %clang_cc1 -triple sh4-unknown-elf -target-cpu sh4 -emit-llvm -o - %s | FileCheck %s --check-prefix=SH4STACK
// PRESH4-LABEL: define{{.*}} i64 @vall(
// PRESH4: vaarg.on_stack:
// PRESH4-NEXT: [[LIM:%.*]] = load ptr, ptr %next_o_limit
// PRESH4-NEXT: store ptr [[LIM]], ptr %next_o
// SH4STACK-LABEL: define{{.*}} i64 @vall(
// SH4STACK: vaarg.on_stack:
// SH4STACK-NEXT: %stack = load ptr, ptr %next_stack
long long vall(int n, ...) {
  __builtin_va_list ap;
  __builtin_va_start(ap, n);
  long long v = __builtin_va_arg(ap, long long);
  __builtin_va_end(ap);
  return v;
}
