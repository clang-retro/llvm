// RUN: %clang_cc1 -triple sm83-none-elf -E -dM < /dev/null | FileCheck %s --implicit-check-not=__i8080__ --implicit-check-not=__z80__ --implicit-check-not=__CPM__

// The SM83 (Game Boy CPU) shares the Z80 target, but it runs neither 8080
// nor Z80 code, so it has its own macros only.

// CHECK-DAG: #define __sm83__ 1
// CHECK-DAG: #define __SM83__ 1
// CHECK-DAG: #define __gbz80__ 1
// CHECK-DAG: #define __SIZEOF_INT__ 2
// CHECK-DAG: #define __SIZEOF_POINTER__ 2
// CHECK-DAG: #define __SIZEOF_DOUBLE__ 4
// CHECK-DAG: #define __BYTE_ORDER__ __ORDER_LITTLE_ENDIAN__
