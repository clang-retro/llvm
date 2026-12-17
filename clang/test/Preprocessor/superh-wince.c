// REQUIRES: superh-registered-target

// Windows CE on SuperH: the GCC macros of the CPU, the Windows CE macros and
// the macros of the Windows CE build files for SuperH.
// RUN: %clang --target=sh4-pc-wince5.0-gnu -dM -E -x c /dev/null \
// RUN:   | FileCheck %s --check-prefixes=CHECK,SH4 --implicit-check-not=WINNT \
// RUN:       --implicit-check-not=SH3
// RUN: %clang --target=sh3-pc-wince5.0-gnu -dM -E -x c /dev/null \
// RUN:   | FileCheck %s --check-prefixes=CHECK,SH3 --implicit-check-not=WINNT \
// RUN:       --implicit-check-not=SH4

// CHECK-DAG: #define _WIN32 1
// CHECK-DAG: #define _WIN32_WCE 0x500
// CHECK-DAG: #define UNDER_CE 0x500
// CHECK-DAG: #define __MINGW32CE__ 1
// CHECK-DAG: #define SHx 1
// CHECK-DAG: #define _SHX_ 1
// CHECK-DAG: #define _M_SH 1
// CHECK-DAG: #define __sh__ 1
// CHECK-DAG: #define __LITTLE_ENDIAN__ 1
// CHECK-DAG: #define __WCHAR_TYPE__ unsigned short
// CHECK-DAG: #define __USER_LABEL_PREFIX__ {{$}}
// CHECK-DAG: #define __BIGGEST_ALIGNMENT__ 8
// SH4-DAG: #define SH4 1
// SH4-DAG: #define _SH4_ 1
// SH4-DAG: #define __SH4_SINGLE__ 1
// SH4-DAG: #define __SH_FPU_DOUBLE__ 1
// SH3-DAG: #define SH3 1
// SH3-DAG: #define _SH3_ 1
// SH3-DAG: #define __sh3__ 1
