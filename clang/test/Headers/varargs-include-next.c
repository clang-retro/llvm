// The <varargs.h> of the C library, when there is one, comes before the
// error of the clang header: a UNIX 98 C library can have one.
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -fsyntax-only -verify -idirafter %t/sys %t/with.c
// RUN: %clang_cc1 -fsyntax-only -verify %t/without.c

//--- sys/varargs.h
#define SYS_VARARGS 1

//--- with.c
// expected-no-diagnostics
#include <varargs.h>
#ifndef SYS_VARARGS
#error "the <varargs.h> of the C library was not used"
#endif

//--- without.c
// expected-error@*:* {{Please use <stdarg.h> instead of <varargs.h>}}
#include <varargs.h>
