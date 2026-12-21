//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include <__config>

#if _LIBCPP_LIBC_NEWLIB && !defined(_WIN32)
// newlib or picolibc in place of the system's own C library.
#  include "debugging/default.ipp"
#elif defined(__linux__)
#  include "debugging/linux.ipp"
#elif defined(__FreeBSD__) || defined(__APPLE__)
#  include "debugging/bsd_like.ipp"
#elif _LIBCPP_HAS_WIN32_API
#  include "debugging/windows.ipp"
#elif defined(_AIX)
#  include "debugging/aix.ipp"
#else
#  include "debugging/default.ipp"
#endif
