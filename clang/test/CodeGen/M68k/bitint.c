// _BitInt is available on M68k, which libc++'s headers need.
// RUN: %clang_cc1 -triple m68k-unknown-cdi -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple m68k-unknown-linux -emit-llvm -o - %s | FileCheck %s

// CHECK: define{{.*}} i37 @mul(i37 noundef %a, i37 noundef %b)
unsigned _BitInt(37) mul(unsigned _BitInt(37) a, unsigned _BitInt(37) b) {
  return a * b;
}
