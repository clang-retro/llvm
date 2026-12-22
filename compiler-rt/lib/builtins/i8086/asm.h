//===-- asm.h - Macros for the 16-bit x86 assembly helpers ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The helpers use the C calling convention of clang for 16-bit x86: the
// arguments are on the stack, the caller pops them, the result is in DX:AX,
// and SI, DI, BP, DS and SS are kept. In the far-code models (medium, large,
// huge) the helpers are far functions. The helpers read their arguments
// through BP, so they work when SS is not DS (16-bit Windows DLLs).
//
//===----------------------------------------------------------------------===//

#ifndef I8086_ASM_H
#define I8086_ASM_H

#if defined(__MEDIUM__) || defined(__LARGE__) || defined(__HUGE__)
#define RA 4 // bytes of the return address
#define CALL(f) lcallw $f@SEG, $f
#define RET lretw
#else
#define RA 2
#define CALL(f) callw f
#define RET retw
#endif

// Word argument N (from 0) after "pushw %bp; movw %sp, %bp".
#define ARG(n) (RA + 2 + 2 * (n))(%bp)

// Start the public function NAME (the C name, with the underscore).
#define FUNCTION(name)                                                         \
  .text;                                                                       \
  .globl name;                                                                 \
  name:

// Make DX:AX its two's complement.
#define NEG32(hi, lo)                                                          \
  negw hi;                                                                     \
  negw lo;                                                                     \
  sbbw $0, hi

#endif
