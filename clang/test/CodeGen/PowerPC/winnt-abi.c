// Windows NT on PowerPC: type sizes, argument passing and va_arg.
// RUN: %clang_cc1 -triple powerpcle-windows-msvc -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple powerpcle-w64-windows-gnu -emit-llvm -o - %s | FileCheck %s

#include <stdarg.h>

// CHECK: target datalayout = "e-m:w-p:32:32-Fi32-i64:64-n32"

_Static_assert(sizeof(long) == 4, "");
_Static_assert(sizeof(long double) == 8, "");
_Static_assert(_Alignof(double) == 8, "");
_Static_assert(_Alignof(long long) == 8, "");
_Static_assert(sizeof(__SIZE_TYPE__) == 4, "");
_Static_assert(sizeof(__WCHAR_TYPE__) == 2, "");

struct S { int a; double d; int b; };

// Structures go by value in the parameter area; larger ones are returned
// through a hidden pointer.
// CHECK-LABEL: define dso_local void @ret_s(ptr dead_on_unwind noalias writable sret(%struct.S) align 8 %agg.result, ptr noundef byval(%struct.S) align 8 %s)
struct S ret_s(struct S s) { return s; }

// A double and a long long start on an 8-byte boundary of va_list.
// CHECK-LABEL: define dso_local double @va_double(i32 noundef %n, ...)
// CHECK: getelementptr inbounds i8, ptr %{{.*}}, i32 7
// CHECK: call ptr @llvm.ptrmask.p0.i32(ptr %{{.*}}, i32 -8)
double va_double(int n, ...) {
  va_list ap;
  va_start(ap, n);
  double d = va_arg(ap, double);
  va_end(ap);
  return d;
}

// An int keeps 4-byte alignment.
// CHECK-LABEL: define dso_local i32 @va_int(i32 noundef %n, ...)
// CHECK-NOT: llvm.ptrmask
// CHECK: ret i32
int va_int(int n, ...) {
  va_list ap;
  va_start(ap, n);
  int i = va_arg(ap, int);
  va_end(ap);
  return i;
}
