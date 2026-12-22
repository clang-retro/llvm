//===-- ashlsi3.S - 32-bit left shift for 16-bit x86 ----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// si_int __ashlsi3(si_int a, int b): a << b, for b from 0 to 31. A count of
// 16 or more moves a word first, a count of 8 or more then moves a byte,
// and the rest is one bit for each step.
//
//===----------------------------------------------------------------------===//

#include "asm.h"

FUNCTION(___ashlsi3)
	pushw	%bp
	movw	%sp, %bp
	movw	ARG(0), %ax
	movw	ARG(1), %dx
	movw	ARG(2), %cx
	cmpw	$16, %cx
	jb	1f
	movw	%ax, %dx
	xorw	%ax, %ax
	subw	$16, %cx
1:	cmpw	$8, %cx
	jb	2f
	movb	%dl, %dh
	movb	%ah, %dl
	movb	%al, %ah
	xorb	%al, %al
	subw	$8, %cx
2:	jcxz	4f
3:
	shlw	%ax
	rclw	%dx
	loop	3b
4:	popw	%bp
	RET
