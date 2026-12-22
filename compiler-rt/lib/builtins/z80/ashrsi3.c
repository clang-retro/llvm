//===-- ashrsi3.c - 32-bit arithmetic right shift -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// si_int __ashrsi3(si_int a, int b): a >> b, with copies of the sign bit in
// from the left,
// for b from 0 to 31, on the Z80, the 8080 and the SM83. A word move, a
// byte move and at most 7 one-bit steps of 16-bit words.
//
//===----------------------------------------------------------------------===//

#include "word32.h"

COMPILER_RT_ABI si_int __ashrsi3(si_int a, int b) {
  hu_int hi = hi16((su_int)a), lo = lo16((su_int)a);
  hu_int fill = (hu_int)(0u - top_bit(hi)); // all ones when a < 0
  if (b >= 16) {
    lo = hi;
    hi = fill;
    b -= 16;
  }
  if (b >= 8) {
    lo = (hu_int)((lo >> 8) | (hi << 8));
    hi = (hu_int)((hi >> 8) | (fill << 8));
    b -= 8;
  }
  for (; b; --b) {
    lo = (hu_int)((lo >> 1) | (hi << 15));
    hi = (hu_int)((hi >> 1) | (fill << 15));
  }
  return (si_int)join16(hi, lo);
}
