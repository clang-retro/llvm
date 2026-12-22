//===-- umodsi3.c - 32-bit unsigned remainder -----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// su_int __umodsi3(su_int a, su_int b): a % b, for the Z80, the 8080 and the
// SM83, by __udivmodsi4.
//
//===----------------------------------------------------------------------===//

#include "word32.h"

COMPILER_RT_ABI su_int __umodsi3(su_int a, su_int b) {
  su_int r;
  __udivmodsi4(a, b, &r);
  return r;
}
