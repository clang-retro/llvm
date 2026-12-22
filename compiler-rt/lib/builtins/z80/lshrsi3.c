//===-- lshrsi3.c - 32-bit logical right shift ----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// su_int __lshrsi3(su_int a, int b): a >> b, with zeros in from the left,
// for b from 0 to 31, on the Z80, the 8080 and the SM83. A word move, a
// byte move and at most 7 one-bit steps of 16-bit words.
//
//===----------------------------------------------------------------------===//

#include "word32.h"

COMPILER_RT_ABI su_int __lshrsi3(su_int a, int b) {
  hu_int hi = hi16(a), lo = lo16(a);
  if (b >= 16) {
    lo = hi;
    hi = 0;
    b -= 16;
  }
  if (b >= 8) {
    lo = (hu_int)((lo >> 8) | (hi << 8));
    hi >>= 8;
    b -= 8;
  }
  for (; b; --b) {
    lo = (hu_int)((lo >> 1) | (hi << 15));
    hi >>= 1;
  }
  return join16(hi, lo);
}
