//===-- mulsi3.c - 32-bit multiplication ----------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The Z80, the 8080 and the SM83 multiply 32-bit values with this; 16-bit
// ones with __mulhi3. The low 32 bits of a * b are
//   lo(a) * lo(b) + ((lo(a) * hi(b) + hi(a) * lo(b)) << 16),
// so one 16 by 16 to 32 bit product and two 16-bit products (__mulhi3) are
// enough. The 32-bit product is shifts and adds of 16-bit words.
//
//===----------------------------------------------------------------------===//

#include "word32.h"

COMPILER_RT_ABI su_int __mulsi3(su_int a, su_int b) {
  hu_int al = lo16(a), bl = lo16(b);
  hu_int hi = (hu_int)(al * hi16(b) + hi16(a) * bl);
  hu_int lo = 0;
  // The multiplicand xh:al moves left; each set bit of bl adds it.
  hu_int xh = 0;
  if (al < bl) { // fewer steps with the smaller value as the multiplier
    hu_int t = al;
    al = bl;
    bl = t;
  }
  while (bl) {
    if (bl & 1) {
      hu_int old = lo;
      lo += al;
      hi += xh + (lo < old);
    }
    xh = (hu_int)(xh << 1) | top_bit(al);
    al <<= 1;
    bl >>= 1;
  }
  return join16(hi, lo);
}
