// REQUIRES: superh-registered-target
// RUN: %clang_cc1 -triple sh4-pc-wince5.0-gnu -emit-llvm %s -o - | FileCheck %s

// The landing pads of the SuperH back end get the exception pointer in r4
// and the selector in r5 (DWARF registers 4 and 5).
void test_eh_return_data_regno(void) {
  volatile int res;
  // CHECK-LABEL: @test_eh_return_data_regno
  // CHECK: store volatile i32 4
  // CHECK: store volatile i32 5
  res = __builtin_eh_return_data_regno(0);
  res = __builtin_eh_return_data_regno(1);
}
