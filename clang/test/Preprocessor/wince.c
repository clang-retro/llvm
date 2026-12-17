// Windows CE targets: the macros of the Windows CE compilers and of MinGW.

// RUN: %clang --target=armv4t-pc-wince5.0-gnu -E -dM %s -o - \
// RUN:   | FileCheck %s --check-prefixes=CHECK,ARM,ARMV4I,V500 \
// RUN:       --implicit-check-not=WINNT --implicit-check-not=__ARM_PCS_VFP
// RUN: %clang --target=armv4-pc-wince-gnu -E -dM %s -o - \
// RUN:   | FileCheck %s --check-prefixes=CHECK,ARM,V500 \
// RUN:       --implicit-check-not=WINNT --implicit-check-not=ARMV4I
// RUN: %clang --target=armv5te-pc-wince6.0-gnu -E -dM %s -o - \
// RUN:   | FileCheck %s --check-prefixes=CHECK,ARM,ARMV5,V600 \
// RUN:       --implicit-check-not=WINNT --implicit-check-not=__ARM_PCS_VFP
// RUN: %clang --target=i486-pc-wince5.0-gnu -E -dM %s -o - \
// RUN:   | FileCheck %s --check-prefixes=CHECK,X86,V500 \
// RUN:       --implicit-check-not=WINNT --implicit-check-not=__ARM_PCS_VFP
// RUN: %clang --target=mipsel-pc-wince5.0-gnu -E -dM %s -o - \
// RUN:   | FileCheck %s --check-prefixes=CHECK,MIPS,MIPSII,V500 \
// RUN:       --implicit-check-not=WINNT --implicit-check-not=_MIPS_FP_
// RUN: %clang --target=mipsel-pc-wince5.0-gnu -march=mips4 -mhard-float -E -dM %s -o - \
// RUN:   | FileCheck %s --check-prefixes=CHECK,MIPS,MIPSIV,V500 \
// RUN:       --implicit-check-not=WINNT

// CHECK-DAG: #define _WIN32 1
// CHECK-DAG: #define __MINGW32CE__ 1
// CHECK-DAG: #define __COREDLL__ 1
// CHECK-DAG: #define __SIZEOF_WCHAR_T__ 2
// V500-DAG: #define _WIN32_WCE 0x500
// V500-DAG: #define UNDER_CE 0x500
// V600-DAG: #define _WIN32_WCE 0x600
// V600-DAG: #define UNDER_CE 0x600

// ARM-DAG: #define ARM 1
// ARM-DAG: #define _ARM_ 1
// ARM-DAG: #define __APCS_32__ 1
// ARMV4I-DAG: #define _M_ARM 4
// ARMV4I-DAG: #define ARMV4I 1
// ARMV4I-DAG: #define _ARMV4I_ 1
// ARMV5-DAG: #define _M_ARM 5
// ARMV5-DAG: #define ARMV4I 1

// X86-DAG: #define _X86_ 1
// X86-DAG: #define x86 1
// X86-DAG: #define _M_IX86 500

// MIPS-DAG: #define MIPS 1
// MIPS-DAG: #define _MIPS_ 1
// MIPS-DAG: #define _M_MRX000 4000
// MIPSII-DAG: #define MIPSII 1
// MIPSII-DAG: #define __mips_soft_float 1
// MIPSIV-DAG: #define MIPSIV 1
// MIPSIV-DAG: #define _MIPS_FP_ 1
