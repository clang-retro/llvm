// RUN: %clang -E -dM --target=i386-ibm-aixps2 %s -o - \
// RUN:   | FileCheck %s --check-prefixes=CHECK,GNU
// RUN: %clang -E -dM --target=i386-ibm-aixps2 -std=c99 %s -o - \
// RUN:   | FileCheck %s --check-prefixes=CHECK,STRICT
// RUN: %clang -E -dM --target=i386-ibm-aixps2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=NOTPPC

// AIX PS/2 predefines what IBM's cc did, but none of the RS/6000 AIX
// macros beyond _AIX.

// CHECK-DAG: #define __unix__ 1
// CHECK-DAG: #define __unix 1
// CHECK-DAG: #define _AIX 1
// CHECK-DAG: #define _I386 1
// CHECK-DAG: #define _U386 1
// CHECK-DAG: #define __AIXPS2__ 1
// CHECK-DAG: #define __ELF__ 1
// CHECK-DAG: #define __i386__ 1
// CHECK-DAG: #define __WCHAR_TYPE__ long unsigned int
// GNU-DAG: #define unix 1
// GNU-DAG: #define AIX 1
// GNU-DAG: #define ps2 1
// STRICT-NOT: #define AIX 1
// STRICT-NOT: #define ps2 1

// NOTPPC-NOT: #define _AIX32
// NOTPPC-NOT: #define __powerpc__
// NOTPPC-NOT: #define __XCOFF__
