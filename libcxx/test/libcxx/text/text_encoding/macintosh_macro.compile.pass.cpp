//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// REQUIRES: std-at-least-c++26

// <text_encoding>

// Compilers for the classic Mac OS predefine the macro Macintosh, which is also
// the name of an enumerator of std::text_encoding::id. The header must compile
// with the macro, and must keep it.

#ifndef Macintosh
#  define Macintosh 1
#endif

#include <text_encoding>

static_assert(Macintosh == 1);

#pragma push_macro("Macintosh")
#undef Macintosh
static_assert(static_cast<int>(std::text_encoding::id::Macintosh) == 2027);
#pragma pop_macro("Macintosh")

static_assert(Macintosh == 1);
