//===-- word32.h - 32-bit helpers built from 16-bit words -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// On the Z80, the 8080 and the SM83 a 32-bit shift by a variable count is a
// call, and the generic helpers shift 32-bit values in their loops. The
// helpers for these processors keep each 32-bit value as two 16-bit words,
// which the compiler shifts by one bit with ADD HL,HL and RRA, and by 8 or 16
// bits with register moves, with no calls.
//
//===----------------------------------------------------------------------===//

#ifndef Z80_WORD32_H
#define Z80_WORD32_H

#include "../int_lib.h"

typedef unsigned short hu_int;

/// Return the low word of a.
static inline hu_int lo16(su_int a) { return (hu_int)a; }

/// Return the high word of a.
static inline hu_int hi16(su_int a) { return (hu_int)(a >> 16); }

/// Return the 32-bit value with the words hi and lo.
static inline su_int join16(hu_int hi, hu_int lo) {
  return ((su_int)hi << 16) | lo;
}

/// Return 1 when the top bit of a is set, else 0.
static inline hu_int top_bit(hu_int a) { return (short)a < 0; }

#endif
