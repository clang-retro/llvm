// REQUIRES: superh-registered-target
// RUN: %clang_cc1 -triple sh5eb-unknown-elf -target-cpu sh5 -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple sh5eb-unknown-elf -target-cpu sh5-nofpu -emit-llvm -o - %s | FileCheck %s --check-prefix=NOFPU

// The SH-5 32-bit ABI (GCC sh64, SHcompact mode). An aggregate of 8 bytes
// or less goes as an integer of its size; the back end puts it at the low
// end of the 64-bit register. A structure with one float or double member
// goes like the member. A larger aggregate goes by value and is returned in
// memory.

struct S1 { char c; };
struct S3 { char c[3]; };
struct S6 { char c[6]; };
struct S8 { int a, b; };
struct S12 { int a, b, c; };
struct SF { float f; };
struct SD { double d; };

// CHECK: define{{.*}} i8 @r1()
// CHECK: define{{.*}} i24 @r3()
// CHECK: define{{.*}} i48 @r6()
// CHECK: define{{.*}} i64 @r8()
// CHECK: define{{.*}} void @r12(ptr {{.*}}sret(%struct.S12) align 4 %agg.result)
// CHECK: define{{.*}} float @rf()
// CHECK: define{{.*}} double @rd()
// NOFPU: define{{.*}} i32 @rf()
// NOFPU: define{{.*}} i64 @rd()
struct S1 r1(void) { struct S1 s = {1}; return s; }
struct S3 r3(void) { struct S3 s = {{1, 2, 3}}; return s; }
struct S6 r6(void) { struct S6 s = {{1, 2, 3, 4, 5, 6}}; return s; }
struct S8 r8(void) { struct S8 s = {1, 2}; return s; }
struct S12 r12(void) { struct S12 s = {1, 2, 3}; return s; }
struct SF rf(void) { struct SF s = {1}; return s; }
struct SD rd(void) { struct SD s = {1}; return s; }

// CHECK: define{{.*}} void @args(i8 %a.coerce, i24 %b.coerce, i48 %c.coerce, i64 %d.coerce, ptr noundef byval(%struct.S12) align 8 {{%.*}}, float %f.coerce, double %g.coerce, i64 noundef %h)
void args(struct S1 a, struct S3 b, struct S6 c, struct S8 d, struct S12 e,
          struct SF f, struct SD g, long long h) {}

// va_list is a pointer to 8-byte slots. A value of less than 8 bytes is
// at the end of its slot on a big-endian CPU; a larger aggregate is in its
// slots.
// CHECK-LABEL: define{{.*}} i32 @va(
// CHECK: [[P:%.*]] = load ptr, ptr %ap
// CHECK: getelementptr inbounds{{.*}} i8, ptr [[P]], i32 8
// CHECK: getelementptr inbounds{{.*}} i8, ptr [[P]], i32 4
// CHECK: [[Q:%.*]] = load ptr, ptr %ap
// CHECK: getelementptr inbounds{{.*}} i8, ptr [[Q]], i32 8
// CHECK: getelementptr inbounds{{.*}} i8, ptr [[Q]], i32 5
// CHECK: [[R:%.*]] = load ptr, ptr %ap
// CHECK: getelementptr inbounds{{.*}} i8, ptr [[R]], i32 16
int va(int n, ...) {
  __builtin_va_list ap;
  __builtin_va_start(ap, n);
  int i = __builtin_va_arg(ap, int);
  struct S3 s = __builtin_va_arg(ap, struct S3);
  struct S12 t = __builtin_va_arg(ap, struct S12);
  __builtin_va_end(ap);
  return i + s.c[0] + t.c;
}
