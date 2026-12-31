// RUN: %clang_cc1 -triple m68k-unknown-netbsd -emit-llvm %s -o - | FileCheck %s --check-prefixes=CHECK,A4
// RUN: %clang_cc1 -triple m68k-unknown-linux -emit-llvm %s -o - | FileCheck %s --check-prefixes=CHECK,A2
// RUN: %clang_cc1 -triple m68k-apple-macos -emit-llvm %s -o - | FileCheck %s --check-prefixes=CHECK,A2

// Each variadic argument takes 4-byte stack slots, and va_arg aligns no
// more than the stack, as GCC does: NetBSD and Linux align double and long
// long to 8 bytes in memory, but not on the stack. The stack is 4-byte
// aligned on NetBSD and 2-byte aligned on the other systems.

#include <stdarg.h>

// CHECK-LABEL: define{{.*}} double @get_double(
// CHECK-NOT: llvm.ptrmask
// CHECK: %argp.cur = load ptr, ptr %{{.*}}
// CHECK: %argp.next = getelementptr inbounds i8, ptr %argp.cur, i32 8
// A4: load double, ptr %argp.cur, align 4
// A2: load double, ptr %argp.cur, align 2
double get_double(int n, ...) {
  va_list ap;
  va_start(ap, n);
  double d = va_arg(ap, double);
  va_end(ap);
  return d;
}

// CHECK-LABEL: define{{.*}} i64 @get_long_long(
// CHECK-NOT: llvm.ptrmask
// CHECK: %argp.next = getelementptr inbounds i8, ptr %argp.cur, i32 8
// A4: load i64, ptr %argp.cur, align 4
// A2: load i64, ptr %argp.cur, align 2
long long get_long_long(int n, ...) {
  va_list ap;
  va_start(ap, n);
  long long v = va_arg(ap, long long);
  va_end(ap);
  return v;
}

// CHECK-LABEL: define{{.*}} i32 @get_int(
// CHECK: %argp.next = getelementptr inbounds i8, ptr %argp.cur, i32 4
// A4: load i32, ptr %argp.cur, align 4
// A2: load i32, ptr %argp.cur, align 2
int get_int(int n, ...) {
  va_list ap;
  va_start(ap, n);
  int v = va_arg(ap, int);
  va_end(ap);
  return v;
}

// A record that the caller passes byval has its bytes in the argument
// slots. va_arg reads the record from there and does not read a pointer
// (issue 183). The next argument comes after the record, rounded up to a
// whole slot.
struct big {
  int a[10];
};

// CHECK-LABEL: define{{.*}} i32 @get_big(
// CHECK: %argp.cur = load ptr, ptr %{{.*}}
// CHECK: %argp.next = getelementptr inbounds i8, ptr %argp.cur, i32 40
// CHECK-NOT: load ptr, ptr %argp.cur
// CHECK: call void @llvm.memcpy{{.*}}(ptr {{.*}}, ptr {{.*}}%argp.cur, i32 40,
int get_big(int n, ...) {
  va_list ap;
  va_start(ap, n);
  struct big b = va_arg(ap, struct big);
  int last = va_arg(ap, int);
  va_end(ap);
  return b.a[0] * 1000 + last;
}

struct three {
  char c[3];
};

// A 3-byte record is at the start of its slot, as the caller puts it, and
// the next argument is 4 bytes on.
// CHECK-LABEL: define{{.*}} i32 @get_three(
// CHECK: %argp.next = getelementptr inbounds i8, ptr %argp.cur, i32 4
// CHECK-NOT: getelementptr inbounds i8, ptr %argp.cur, i32 1
// CHECK: call void @llvm.memcpy{{.*}}(ptr {{.*}}, ptr {{.*}}%argp.cur, i32 3,
int get_three(int n, ...) {
  va_list ap;
  va_start(ap, n);
  struct three t = va_arg(ap, struct three);
  va_end(ap);
  return t.c[0] + t.c[2];
}
