// RUN: %clang_cc1 -triple m68k-cdi -E -dM %s -o %t
// RUN: FileCheck %s < %t
// RUN: FileCheck %s --check-prefix=CDI < %t
// RUN: FileCheck %s --check-prefix=NOT < %t
// RUN: %clang_cc1 -triple m68k-os9 -E -dM %s -o %t.os9
// RUN: FileCheck %s < %t.os9
// RUN: FileCheck %s --check-prefix=NOT --check-prefix=NOTCDI < %t.os9

// OS-9/68K predefines OSK, as the Microware C compiler does, and __OS9__.
// CD-RTOS (the OS-9 of the Philips CD-i) also predefines __CDI__ and
// __CDRTOS__.

// CHECK-DAG: #define OSK 1
// CHECK-DAG: #define __OSK 1
// CHECK-DAG: #define __OSK__ 1
// CHECK-DAG: #define __OS9__ 1
// CHECK-DAG: #define __m68k__ 1
// CHECK-DAG: #define __SIZEOF_LONG_DOUBLE__ 8
// CHECK-DAG: #define __SIZEOF_POINTER__ 4
// CHECK-DAG: #define __SIZEOF_INT__ 4

// CDI-DAG: #define __CDI__ 1
// CDI-DAG: #define __CDRTOS__ 1

// NOT-NOT: #define __linux__
// NOT-NOT: #define __unix__
// NOT-NOT: #define __TOS__
// NOTCDI-NOT: #define __CDI__
