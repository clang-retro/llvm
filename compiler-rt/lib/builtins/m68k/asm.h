//===-- asm.h - Helpers for 68000 assembly in compiler-rt -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The assembly.h macros put several directives on a line with ";", which
// starts a comment in m68k assembly. These assembler macros spell out the
// directives one per line.
//
// Mach-O (NeXTSTEP) has no .type, .size or .hidden, and C names have a
// leading underscore there: write C names as SYM(name).
//
//===----------------------------------------------------------------------===//

#ifdef __MACH__
#define SYM(name) _##name
#else
#define SYM(name) name
#endif

// FUNCTION name: start the global function name.
	.macro FUNCTION name
	.text
	.p2align 1
	.globl \name
#ifdef __MACH__
#ifdef VISIBILITY_HIDDEN
	.private_extern \name
#endif
#else
	.type \name,@function
#ifdef VISIBILITY_HIDDEN
	.hidden \name
#endif
#endif
\name:
	.endm

// END name: end the function name.
	.macro END name
#ifndef __MACH__
	.size \name, .-\name
#endif
	.endm

// NOEXECSTACK: mark the object as not needing an executable stack.
	.macro NOEXECSTACK
#ifndef __MACH__
	.section .note.GNU-stack,"",@progbits
#endif
	.endm
