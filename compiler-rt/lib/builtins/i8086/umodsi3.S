//===-- umodsi3.S - 32-bit unsigned remainder for 16-bit x86 --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// su_int __umodsi3(su_int a, su_int b): a % b.
//
//===----------------------------------------------------------------------===//

#include "asm.h"

FUNCTION(___umodsi3)
	pushw	%bp
	movw	%sp, %bp
	movw	ARG(0), %ax
	movw	ARG(1), %dx
	movw	ARG(2), %bx
	movw	ARG(3), %cx
	CALL(___i8086_udivmodsi)
	movw	%bx, %ax
	movw	%cx, %dx
	popw	%bp
	RET
