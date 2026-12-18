//===-- sdivsi3.c - SuperH signed 32-bit division -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The SuperH back end calls __sdivsi3 for a signed 32-bit division, as GCC
// does. The unsigned division has the generic name __udivsi3.
//
//===----------------------------------------------------------------------===//

#include "../int_lib.h"

COMPILER_RT_ABI si_int __divsi3(si_int a, si_int b);

/// Returns a / b, rounded toward zero.
COMPILER_RT_ABI si_int __sdivsi3(si_int a, si_int b) { return __divsi3(a, b); }
