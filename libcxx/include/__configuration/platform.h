// -*- C++ -*-
//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef _LIBCPP___CONFIGURATION_PLATFORM_H
#define _LIBCPP___CONFIGURATION_PLATFORM_H

#include <__config_site>

#ifndef _LIBCPP_HAS_NO_PRAGMA_SYSTEM_HEADER
#  pragma GCC system_header
#endif

#if defined(__ELF__)
#  define _LIBCPP_OBJECT_FORMAT_ELF 1
#elif defined(__MACH__)
#  define _LIBCPP_OBJECT_FORMAT_MACHO 1
#elif defined(_WIN32)
#  define _LIBCPP_OBJECT_FORMAT_COFF 1
#elif defined(__wasm__)
#  define _LIBCPP_OBJECT_FORMAT_WASM 1
#elif defined(_AIX) && !defined(__ELF__)
#  define _LIBCPP_OBJECT_FORMAT_XCOFF 1
#else
// ... add new file formats here ...
#endif

// IBM's AIX with its own C library. Not AIX PS/2 (ELF objects), and not
// AIX with picolibc (clang-retro's SDK), which libc++ treats as newlib.
#if defined(_AIX) && !defined(__ELF__) && !_LIBCPP_LIBC_NEWLIB
#  define _LIBCPP_AIX_LIBC 1
#else
#  define _LIBCPP_AIX_LIBC 0
#endif

#if defined(__MVS__)
#  include <features.h> // for __NATIVE_ASCII_F
#endif

// Need to detect which libc we're using if we're on Linux.
#if (defined(__linux__) || defined(__AMDGPU__) || defined(__NVPTX__)) && __has_include(<features.h>)
#  include <features.h>
#  if defined(__GLIBC_PREREQ)
#    define _LIBCPP_GLIBC_PREREQ(a, b) __GLIBC_PREREQ(a, b)
#  else
#    define _LIBCPP_GLIBC_PREREQ(a, b) 0
#  endif // defined(__GLIBC_PREREQ)
#else
#  define _LIBCPP_GLIBC_PREREQ(a, b) 0
#endif

#ifndef __BYTE_ORDER__
#  error                                                                                                               \
      "Your compiler doesn't seem to define __BYTE_ORDER__, which is required by libc++ to know the endianness of your target platform"
#endif

#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#  define _LIBCPP_LITTLE_ENDIAN
#elif __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#  define _LIBCPP_BIG_ENDIAN
#endif // __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__

// Small targets: a program has 64 KiB of code (the 8086 in 16-bit DOS),
// 64 KiB of memory for its code and data (the MOS 6502), or shares 1 MB with
// the system and its graphics (the CD-i). On them, libc++ uses smaller
// algorithms, and keeps rarely used code out of programs that do not use it.
#if defined(__I86__) || defined(__mos__) || defined(__CDI__)
#  define _LIBCPP_SMALL_TARGET 1
#else
#  define _LIBCPP_SMALL_TARGET 0
#endif

#endif // _LIBCPP___CONFIGURATION_PLATFORM_H
