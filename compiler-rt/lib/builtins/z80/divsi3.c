//===-- divsi3.c - 32-bit signed quotient ---------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// si_int __divsi3(si_int a, si_int b): a / b, rounded toward zero, for the Z80,
// the 8080 and the SM83, by __udivmodsi4.
//
//===----------------------------------------------------------------------===//

#include "word32.h"

COMPILER_RT_ABI si_int __divsi3(si_int a, si_int b) {
  su_int ua = a < 0 ? 0u - (su_int)a : (su_int)a;
  su_int ub = b < 0 ? 0u - (su_int)b : (su_int)b;
  su_int q = __udivmodsi4(ua, ub, 0);
  return (si_int)((a < 0) != (b < 0) ? 0u - q : q);
}
