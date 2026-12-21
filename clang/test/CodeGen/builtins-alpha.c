// REQUIRES: alpha-registered-target
// RUN: %clang_cc1 -triple alpha-pc-windows4.0-gnu -emit-llvm %s -o - | FileCheck %s

// The landing pads of the Alpha back end get the exception pointer in a0
// and the selector in a1 (DWARF registers 16 and 17).
void test_eh_return_data_regno(void) {
  volatile int res;
  // CHECK-LABEL: @test_eh_return_data_regno
  // CHECK: store volatile i32 16
  // CHECK: store volatile i32 17
  res = __builtin_eh_return_data_regno(0);
  res = __builtin_eh_return_data_regno(1);
}
