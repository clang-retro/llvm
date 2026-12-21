//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef _LIBCPP_SRC_INCLUDE_RYU_SMALL_FLOAT_H
#define _LIBCPP_SRC_INCLUDE_RYU_SMALL_FLOAT_H

// Decimal forms of floating-point values for small targets
// (_LIBCPP_SMALL_TARGET). Ryu needs about 10 KB of tables for the shortest
// form, more than 64 KiB of tables for a given precision, and many 64x64-bit
// multiplications: more than a 6502 can hold. This file uses exact big
// integers instead. The code is less than 3 KB, but slower.
//
// __shortest uses the free-format algorithm of Steele and White, as Burger and
// Dybvig give it. The result is the same as from Ryu: the shortest decimal
// number that rounds to the value, and of those the nearest to the value. A
// tie goes to the even digit. When the binary mantissa is even, a decimal
// number on a boundary rounds to the value, as in Ryu.
//
// __to_chars_shortest writes such a number as Ryu's __to_chars does, with no
// 64-bit arithmetic.
//
// __fixed and __exponent write a value with a given precision, as Ryu's
// __d2fixed_buffered_n and __d2exp_buffered_n do. They round the exact value
// to the nearest, and a tie goes to the even digit.

#include <__config>
#include <charconv>
#include <cstdint>
#include <cstring>


_LIBCPP_BEGIN_NAMESPACE_STD

namespace __small_float {

// A nonnegative integer of up to 148 bytes, low byte first. The largest
// number is about 2^1130: a subnormal double multiplied by 10^324.
struct __big {
  static constexpr int __capacity = 148;
  uint8_t __d[__capacity];
  int __n; // The number of bytes in use. Bytes from __n up are zero.
};

/// Sets __a to __v.
__attribute__((__noinline__)) inline void __set(__big& __a, uint64_t __v) {
  for (int __i = 0; __i < __big::__capacity; ++__i)
    __a.__d[__i] = 0;
  __a.__n = 0;
  while (__v) {
    __a.__d[__a.__n++] = static_cast<uint8_t>(__v);
    __v >>= 8;
  }
}

/// Multiplies __a by __f.
__attribute__((__noinline__)) inline void __mul(__big& __a, uint8_t __f) {
  unsigned __carry = 0;
  for (int __i = 0; __i < __a.__n; ++__i) {
    unsigned __p = __a.__d[__i] * __f + __carry;
    __a.__d[__i] = static_cast<uint8_t>(__p);
    __carry      = __p >> 8;
  }
  if (__carry)
    __a.__d[__a.__n++] = static_cast<uint8_t>(__carry);
}

/// Multiplies __a by 10^__k.
__attribute__((__noinline__)) inline void __mul_pow10(__big& __a, int __k) {
  for (; __k >= 2; __k -= 2)
    __mul(__a, 100);
  if (__k)
    __mul(__a, 10);
}

/// Multiplies __a by 2^__k.
__attribute__((__noinline__)) inline void __shl(__big& __a, int __k) {
  for (; __k >= 4; __k -= 4)
    __mul(__a, 16);
  if (__k)
    __mul(__a, static_cast<uint8_t>(1 << __k));
}

/// Returns __a + __b compared with __c: negative, zero or positive.
__attribute__((__noinline__)) inline int __cmp_sum(const __big& __a, const __big& __b, const __big& __c) {
  // Add from the low byte up and keep the sign of the last byte that differs.
  // The bytes from __n up are zero, so the loop stops one byte past the
  // longest number.
  int __end = __a.__n > __b.__n ? __a.__n : __b.__n;
  if (__c.__n > __end)
    __end = __c.__n;
  if (__end < __big::__capacity)
    ++__end;
  int __result     = 0;
  unsigned __carry = 0;
  for (int __i = 0; __i < __end; ++__i) {
    unsigned __s = __a.__d[__i] + __b.__d[__i] + __carry;
    __carry      = __s >> 8;
    uint8_t __lo = static_cast<uint8_t>(__s);
    if (__lo != __c.__d[__i])
      __result = __lo < __c.__d[__i] ? -1 : 1;
  }
  return __carry ? 1 : __result;
}

/// Returns __a compared with __b: negative, zero or positive.
__attribute__((__noinline__)) inline int __cmp(const __big& __a, const __big& __b) {
  if (__a.__n != __b.__n)
    return __a.__n < __b.__n ? -1 : 1;
  for (int __i = __a.__n - 1; __i >= 0; --__i)
    if (__a.__d[__i] != __b.__d[__i])
      return __a.__d[__i] < __b.__d[__i] ? -1 : 1;
  return 0;
}

/// Sets __a to __a - __b. __a is not less than __b.
__attribute__((__noinline__)) inline void __sub(__big& __a, const __big& __b) {
  unsigned __borrow = 0;
  for (int __i = 0; __i < __a.__n; ++__i) {
    unsigned __d = __a.__d[__i] - __b.__d[__i] - __borrow;
    __a.__d[__i] = static_cast<uint8_t>(__d);
    __borrow     = (__d >> 8) & 1;
  }
  while (__a.__n && !__a.__d[__a.__n - 1])
    --__a.__n;
}

/// Returns the place of the highest set bit of __a (not zero): floor(log2(__a)).
__attribute__((__noinline__)) inline int __top_bit(const __big& __a) {
  int __bit = 8 * __a.__n - 1;
  for (uint8_t __top = __a.__d[__a.__n - 1]; !(__top & 0x80); __top <<= 1)
    --__bit;
  return __bit;
}

// The shortest decimal form: __length digits in the caller's buffer (most
// significant first), times 10^__exponent.
struct __decimal {
  int __length;
  int32_t __exponent;
};

/// Writes to __digits (17 bytes or more) the shortest decimal number that
/// rounds to __f * 2^__e, and returns its length and exponent. __f is not
/// zero. __lower_closer is true when the next lower value is half as far as
/// the next higher one (__f is a power of two and not the smallest exponent).
/// The boundaries are inclusive when __f is even.
__attribute__((__noinline__)) inline __decimal
__shortest(uint64_t __f, int32_t __e, bool __lower_closer, char* const __digits) {
  // value = __r / __s, and the halfway points to the neighbors are
  // (__r - __m_minus) / __s and (__r + __m_plus) / __s.
  __big __r, __s, __m_plus, __m_minus;
  const int __scale = __lower_closer ? 2 : 1;
  __set(__r, __f);
  __shl(__r, __scale);
  __set(__s, 1);
  __shl(__s, __scale);
  __set(__m_plus, 1);
  __shl(__m_plus, __scale - 1);
  __set(__m_minus, 1);
  if (__e >= 0) {
    __shl(__r, __e);
    __shl(__m_plus, __e);
    __shl(__m_minus, __e);
  } else {
    __shl(__s, -__e);
  }

  // Estimate k = ceil(log10(value)) from floor(log2(value)). The estimate is
  // never too large; the loop below corrects it upward.
  // __r is __f * 2^__scale, times 2^__e when __e is not negative.
  int32_t __bits = (__e < 0 ? __e : 0) + __top_bit(__r) - __scale;
  // log10(2) is between 1233/4096 and 1234/4096. The shift rounds down.
  int __k = static_cast<int>(-((-__bits * (__bits >= 0 ? 1233 : 1234)) >> 12));
  if (__k >= 0) {
    __mul_pow10(__s, __k);
  } else {
    __mul_pow10(__r, -__k);
    __mul_pow10(__m_plus, -__k);
    __mul_pow10(__m_minus, -__k);
  }

  const bool __even = (__f & 1) == 0;
  const int __high  = __even ? 0 : 1; // __r + __m_plus must reach __s + __high
  while (__cmp_sum(__r, __m_plus, __s) >= __high) {
    __mul(__s, 10);
    ++__k;
  }

  // Generate the digits.
  int __count = 0;
  for (;;) {
    __mul(__r, 10);
    __mul(__m_plus, 10);
    __mul(__m_minus, 10);
    char __digit = '0';
    while (__cmp(__r, __s) >= 0) {
      __sub(__r, __s);
      ++__digit;
    }
    // Low: the digit alone rounds to the value. High: the digit plus one does.
    const int __low_cmp  = __cmp(__r, __m_minus);
    const bool __low     = __even ? __low_cmp <= 0 : __low_cmp < 0;
    const bool __high_ok = __cmp_sum(__r, __m_plus, __s) >= __high;
    if (__low && __high_ok) {
      // Both round to the value: take the nearer, or the even digit on a tie.
      const int __half = __cmp_sum(__r, __r, __s);
      if (__half > 0 || (__half == 0 && (__digit & 1)))
        ++__digit;
    } else if (__high_ok) {
      ++__digit;
    }
    __digits[__count++] = __digit;
    if (__low || __high_ok)
      break;
  }
  return {__count, static_cast<int32_t>(__k - __count)};
}

inline to_chars_result __fixed(char* __first, char* __last, double __value, uint32_t __precision);

/// Writes __digits (__length digits, most significant first) times
/// 10^__exponent, the shortest form of __value, to [__first, __last) in format
/// __fmt: chars_format{} (the shorter of fixed and scientific), fixed,
/// scientific or general. The output is the same as from Ryu's __to_chars.
__attribute__((__noinline__)) inline to_chars_result __to_chars_shortest(
    char* __first, char* const __last, const char* const __digits, const int __length, const int32_t __exponent,
    chars_format __fmt, const double __value) {
  const int32_t __sci_exponent = __exponent + __length - 1;

  if (__fmt == chars_format{}) {
    // Fixed when it is not longer than scientific.
    const int32_t __lower = __length == 1 ? -3 : -(__length + 3);
    const int32_t __upper = __length == 1 ? 4 : 5;
    __fmt = __lower <= __exponent && __exponent <= __upper ? chars_format::fixed : chars_format::scientific;
  } else if (__fmt == chars_format::general) {
    // C11 7.21.6.1/8 with P = 6.
    __fmt = -4 <= __sci_exponent && __sci_exponent < 6 ? chars_format::fixed : chars_format::scientific;
  }

  if (__fmt == chars_format::fixed) {
    // An integer with zeros after the digits is exact only in the full form:
    // for example, 1e23 is 99999999999999991611392. The C library prints it.
    if (__exponent > 0)
      return __fixed(__first, __last, __value, 0);
    // "1729", "17.29" or "0.001729".
    const int32_t __whole = __length + __exponent;
    const int32_t __total = __exponent == 0 ? __length : __whole > 0 ? __length + 1 : 2 - __exponent;
    if (__last - __first < __total)
      return {__last, errc::value_too_large};
    char* __out = __first;
    if (__whole <= 0) {
      *__out++ = '0';
      *__out++ = '.';
      for (int32_t __i = __whole; __i < 0; ++__i)
        *__out++ = '0';
    }
    for (int __i = 0; __i < __length; ++__i) {
      *__out++ = __digits[__i];
      if (__i + 1 == __whole && __i + 1 < __length)
        *__out++ = '.';
    }
    return {__out, errc{}};
  }

  // "1.729e+03": the digits, the point if there are two or more digits, and
  // an exponent of two or three digits.
  const int32_t __abs_exponent = __sci_exponent < 0 ? -__sci_exponent : __sci_exponent;
  const int32_t __total        = __length + (__length > 1) + (__abs_exponent < 100 ? 4 : 5);
  if (__last - __first < __total)
    return {__last, errc::value_too_large};
  char* __out = __first;
  *__out++    = __digits[0];
  if (__length > 1) {
    *__out++ = '.';
    for (int __i = 1; __i < __length; ++__i)
      *__out++ = __digits[__i];
  }
  *__out++ = 'e';
  *__out++ = __sci_exponent < 0 ? '-' : '+';
  if (__abs_exponent >= 100)
    *__out++ = static_cast<char>('0' + __abs_exponent / 100);
  *__out++ = static_cast<char>('0' + __abs_exponent / 10 % 10);
  *__out++ = static_cast<char>('0' + __abs_exponent % 10);
  return {__out, errc{}};
}

/// Sets __r and __s so that __r / __s is __f * 2^__e times 10^-__x, from 1 up
/// to but not including 10, and returns __x: floor(log10(__f * 2^__e)). __f
/// is not zero.
__attribute__((__noinline__)) inline int32_t __normalize(__big& __r, __big& __s, uint64_t __f, int32_t __e) {
  __set(__r, __f);
  __set(__s, 1);
  // floor(log2(value)), then a lower bound of floor(log10(value)). The loop
  // below corrects it upward.
  const int32_t __bits = __e + __top_bit(__r);
  if (__e >= 0)
    __shl(__r, __e);
  else
    __shl(__s, -__e);
  // log10(2) is between 1233/4096 and 1234/4096. The shift rounds down.
  int32_t __x = (__bits * (__bits >= 0 ? 1233 : 1234)) >> 12;
  if (__x >= 0)
    __mul_pow10(__s, __x);
  else
    __mul_pow10(__r, -__x);

  // Make __s ten times larger until __r / __s is less than 1, then make __r
  // ten times larger to undo the last step.
  for (;;) {
    __mul(__s, 10);
    if (__cmp(__r, __s) < 0)
      break;
    ++__x;
  }
  __mul(__r, 10);
  return __x;
}

/// Returns the next decimal digit of __r / __s (less than 10), and sets __r to
/// 10 times the remainder.
__attribute__((__noinline__)) inline char __next_digit(__big& __r, const __big& __s) {
  char __digit = '0';
  if (__r.__n) {
    while (__cmp(__r, __s) >= 0) {
      __sub(__r, __s);
      ++__digit;
    }
    __mul(__r, 10);
  }
  return __digit;
}

/// Returns true when the digits written so far must round up. __r / __s is
/// 10 times the part after the last digit; __odd is true when the last digit
/// is odd. Changes __s.
__attribute__((__noinline__)) inline bool __round_up(const __big& __r, __big& __s, bool __odd) {
  __mul(__s, 5);
  const int __c = __cmp(__r, __s);
  return __c > 0 || (__c == 0 && __odd);
}

/// Adds one to the decimal number in [__first, __last), and steps over a
/// decimal point. Returns true when the carry goes out of the first digit; the
/// digits are then all zero.
__attribute__((__noinline__)) inline bool __increment(char* const __first, char* __last) {
  while (__last != __first) {
    char& __c = *--__last;
    if (__c == '.')
      continue;
    if (__c != '9') {
      ++__c;
      return false;
    }
    __c = '0';
  }
  return true;
}

/// Gets the mantissa and the binary exponent of __value, with no sign.
inline void __decode(double __value, uint64_t& __f, int32_t& __e) {
  uint64_t __bits;
  std::memcpy(&__bits, &__value, sizeof(__bits));
  __f                      = __bits & ((uint64_t{1} << 52) - 1);
  const uint32_t __biased = static_cast<uint32_t>(__bits >> 52) & 0x7ff;
  if (__biased) {
    __f |= uint64_t{1} << 52;
    __e = static_cast<int32_t>(__biased) - 1075;
  } else {
    __e = -1074;
  }
}

/// Writes __value (finite) in fixed notation with __precision digits after
/// the point to [__first, __last), as Ryu's __d2fixed_buffered_n does.
__attribute__((__noinline__)) inline to_chars_result
__fixed(char* const __first, char* const __last, const double __value, const uint32_t __precision) {
  uint64_t __f;
  int32_t __e;
  __decode(__value, __f, __e);
  __big __r, __s;
  const int32_t __x = __f ? __normalize(__r, __s, __f, __e) : 0;
  if (!__f)
    __set(__r, 0);

  // The digits go from place __top (10^__top) down to place -__precision.
  const int32_t __top  = __x > 0 ? __x : 0;
  const uint32_t __size = static_cast<uint32_t>(__top) + 1 + (__precision ? __precision + 1 : 0);
  const uint32_t __room = static_cast<uint32_t>(__last - __first);
  if (__precision > 0x7fffffff - 400 || __size > __room)
    return {__last, errc::value_too_large};

  const int32_t __bottom = -static_cast<int32_t>(__precision);
  char* __out            = __first;
  for (int32_t __place = __top; __place >= __bottom; --__place) {
    if (__place == -1)
      *__out++ = '.';
    *__out++ = __place > __x ? '0' : __next_digit(__r, __s);
  }

  // Round when the first digit of the value is at most one place below the
  // last place written. Otherwise the value is less than half of one unit.
  if (__f && __x >= __bottom - 1 && __round_up(__r, __s, (__out[-1] - '0') & 1) && __increment(__first, __out)) {
    if (__size == __room)
      return {__last, errc::value_too_large};
    std::memmove(__first + 1, __first, __size);
    *__first = '1';
    ++__out;
  }
  return {__out, errc{}};
}

/// Writes __value (finite) in scientific notation with __precision digits
/// after the point to [__first, __last), as Ryu's __d2exp_buffered_n does.
__attribute__((__noinline__)) inline to_chars_result
__exponent(char* const __first, char* const __last, const double __value, const uint32_t __precision) {
  uint64_t __f;
  int32_t __e;
  __decode(__value, __f, __e);
  __big __r, __s;
  int32_t __x = __f ? __normalize(__r, __s, __f, __e) : 0;
  if (!__f)
    __set(__r, 0);

  // The digits, the point if the precision is not zero, and "e+00".
  const uint32_t __room = static_cast<uint32_t>(__last - __first);
  if (__precision > 0x7fffffff - 400 || 1 + (__precision ? __precision + 1 : 0) + 4 > __room)
    return {__last, errc::value_too_large};

  char* __out = __first;
  *__out++    = __next_digit(__r, __s);
  if (__precision) {
    *__out++ = '.';
    for (uint32_t __i = 0; __i < __precision; ++__i)
      *__out++ = __next_digit(__r, __s);
  }
  if (__f && __round_up(__r, __s, (__out[-1] - '0') & 1) && __increment(__first, __out)) {
    // All nines became zeros: 9.99 is now 10.0, written as 1.00.
    *__first = '1';
    ++__x;
  }

  const int __abs = static_cast<int>(__x < 0 ? -__x : __x);
  if (__abs >= 100 && __out + 5 > __last)
    return {__last, errc::value_too_large};
  *__out++ = 'e';
  *__out++ = __x < 0 ? '-' : '+';
  if (__abs >= 100)
    *__out++ = static_cast<char>('0' + __abs / 100);
  *__out++ = static_cast<char>('0' + __abs / 10 % 10);
  *__out++ = static_cast<char>('0' + __abs % 10);
  return {__out, errc{}};
}

} // namespace __small_float

_LIBCPP_END_NAMESPACE_STD

#endif // _LIBCPP_SRC_INCLUDE_RYU_SMALL_FLOAT_H
