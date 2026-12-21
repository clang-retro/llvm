// REQUIRES: ia64-registered-target
// RUN: %clang_cc1 -triple ia64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s

// A landing pad gets the exception object in r15 and the selector in r16;
// the personality routine can also use r17 and r18.

// CHECK-LABEL: define {{.*}} @regs(
// CHECK: store i32 15,
// CHECK: store i32 16,
// CHECK: store i32 17,
// CHECK: store i32 18,
void regs(int *r) {
  r[0] = __builtin_eh_return_data_regno(0);
  r[1] = __builtin_eh_return_data_regno(1);
  r[2] = __builtin_eh_return_data_regno(2);
  r[3] = __builtin_eh_return_data_regno(3);
}
