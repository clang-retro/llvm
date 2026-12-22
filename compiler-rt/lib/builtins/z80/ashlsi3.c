//===-- ashlsi3.c - 32-bit left shift -------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// si_int __ashlsi3(si_int a, int b): a << b,
// for b from 0 to 31, on the Z80, the 8080 and the SM83. A word move, a
// byte move and at most 7 one-bit steps of 16-bit words.
//
//===----------------------------------------------------------------------===//

#include "word32.h"

COMPILER_RT_ABI si_int __ashlsi3(si_int a, int b) {
  hu_int hi = hi16((su_int)a), lo = lo16((su_int)a);
  if (b >= 16) {
    hi = lo;
    lo = 0;
    b -= 16;
  }
  if (b >= 8) {
    hi = (hu_int)((hi << 8) | (lo >> 8));
    lo <<= 8;
    b -= 8;
  }
  for (; b; --b) {
    hi = (hu_int)((hi << 1) | top_bit(lo));
    lo <<= 1;
  }
  return (si_int)join16(hi, lo);
}
