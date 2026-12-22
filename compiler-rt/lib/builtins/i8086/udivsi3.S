//===-- udivsi3.S - 32-bit unsigned quotient for 16-bit x86 ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// su_int __udivsi3(su_int a, su_int b): a / b.
//
//===----------------------------------------------------------------------===//

#include "asm.h"

FUNCTION(___udivsi3)
	pushw	%bp
	movw	%sp, %bp
	movw	ARG(0), %ax
	movw	ARG(1), %dx
	movw	ARG(2), %bx
	movw	ARG(3), %cx
	CALL(___i8086_udivmodsi)
	popw	%bp
	RET
