//===-- udivmodsi4.c - 32-bit unsigned division ---------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// su_int __udivmodsi4(su_int a, su_int b, su_int *rem): a / b, and a % b in
// *rem, for the Z80, the 8080 and the SM83. The other 32-bit division
// helpers call this. It divides one bit for each step, with the remainder
// and the dividend as 16-bit words, and skips the steps for the leading
// zero words and bytes of the dividend.
//
//===----------------------------------------------------------------------===//

#include "word32.h"

// The Z80 and the 8080 use udivmodsi4.S; the SM83 has no EX DE,HL.
#ifdef __sm83__

COMPILER_RT_ABI su_int __udivmodsi4(su_int a, su_int b, su_int *rem) {
  hu_int nh = hi16(a), nl = lo16(a); // dividend, then quotient bits
  hu_int dh = hi16(b), dl = lo16(b);
  hu_int rh = 0, rl = 0;             // partial remainder
  unsigned char steps = 32;
  if (nh == 0) { // skip the leading zero word
    nh = nl;
    nl = 0;
    steps = 16;
  }
  if ((nh >> 8) == 0) { // and a leading zero byte
    nh = (hu_int)((nh << 8) | (nl >> 8));
    nl <<= 8;
    steps -= 8;
  }
  do {
    // Move the next dividend bit into the remainder.
    rh = (hu_int)((rh << 1) | top_bit(rl));
    rl = (hu_int)((rl << 1) | top_bit(nh));
    nh = (hu_int)((nh << 1) | top_bit(nl));
    nl <<= 1;
    if (rh > dh || (rh == dh && rl >= dl)) {
      hu_int old = rl;
      rl -= dl;
      rh -= dh + (rl > old);
      nl |= 1;
    }
  } while (--steps);
  if (rem)
    *rem = join16(rh, rl);
  return join16(nh, nl);
}

#endif
