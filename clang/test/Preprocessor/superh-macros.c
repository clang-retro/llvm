// REQUIRES: superh-registered-target

// The macros are the macros of GCC for each -mN option.
// RUN: %clang --target=sh-unknown-elf -m1 -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,LE,SH1,NOFPU
// RUN: %clang --target=sh-unknown-elf -m2 -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,LE,SH2,NOFPU
// RUN: %clang --target=sh-unknown-elf -m2e -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,LE,SH2E,SONLY
// RUN: %clang --target=sh-unknown-elf -m3 -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,LE,SH3,NOFPU
// RUN: %clang --target=sh-unknown-elf -m3e -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,LE,SH3E,SONLY
// RUN: %clang --target=sh-unknown-elf -m4 -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,LE,SH4,DOUBLE
// RUN: %clang --target=sh-unknown-elf -m4-nofpu -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,LE,SH4NOFPU,NOFPU
// RUN: %clang --target=sh-unknown-elf -m4-single -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,LE,SH4SINGLE,DOUBLE
// RUN: %clang --target=sh-unknown-elf -m4-single-only -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,LE,SH4SONLY,SONLY
// RUN: %clang --target=sh-unknown-elf -m4a -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,LE,SH4A,DOUBLE
// RUN: %clang --target=sh4eb-unknown-elf -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,BE,SH4,DOUBLE
// RUN: %clang --target=sheb-unknown-elf -m2a -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,BE,SH2A,DOUBLE
// RUN: %clang --target=sheb-unknown-elf -m2a-single -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,BE,SH2ASINGLE,DOUBLE
// RUN: %clang --target=sheb-unknown-elf -m2a-single-only -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,BE,SH2ASONLY,SONLY
// RUN: %clang --target=sheb-unknown-elf -m2a-nofpu -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,BE,SH2ANOFPU,NOFPU

// Without an FPU there is no FPU macro. With a single-precision FPU there
// is no double-precision macro.
// RUN: %clang --target=sh-unknown-elf -m3 -dM -E -x c /dev/null | not grep __SH_FPU_ANY__
// RUN: %clang --target=sh-unknown-elf -m4-nofpu -dM -E -x c /dev/null | not grep __SH_FPU_ANY__
// RUN: %clang --target=sh-unknown-elf -m4-single-only -dM -E -x c /dev/null | not grep __SH_FPU_DOUBLE__
// RUN: %clang --target=sheb-unknown-elf -m2a-nofpu -dM -E -x c /dev/null | not grep __SH_FPU_ANY__
// RUN: %clang --target=sheb-unknown-elf -m2a-single-only -dM -E -x c /dev/null | not grep __SH_FPU_DOUBLE__
// The SH-2A is not an SH-2 for the macros, as in GCC.
// RUN: %clang --target=sheb-unknown-elf -m2a -dM -E -x c /dev/null | not grep -E "__SH2__|__SH2E__"
// RUN: %clang --target=sh-unknown-elf -m4al -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,LE,SH4AL,NOFPU
// RUN: %clang --target=sh-unknown-elf -mj2 -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,LE,SH2,NOFPU
// RUN: %clang --target=sh-unknown-elf -mcpu=sh-dsp -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,LE,SH2,NOFPU
// RUN: %clang --target=sh-unknown-elf -mcpu=sh3-dsp -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,LE,SH3,NOFPU
// RUN: %clang --target=sh4-unknown-linux-gnu -dM -E -x c /dev/null | FileCheck %s --check-prefix=LINUX
// The SH-5 in SHcompact mode: __SH5__ is the pointer size of the ABI.
// RUN: %clang --target=sheb-unknown-elf -m5-compact -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,BE,SH5,DOUBLE
// RUN: %clang --target=sheb-unknown-elf -m5-compact-nofpu -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,BE,SH5,SH5NOFPU,NOFPU
// RUN: %clang --target=sheb-unknown-elf -m5-compact -dM -E -x c /dev/null | not grep -E "__SH4|__SH3__"

// The SH-5 in SHmedia mode: __SHMEDIA__ is 1, as with GCC.
// RUN: %clang --target=sheb-unknown-elf -m5-32media -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,BE,SH5MEDIA,SH5MEDIAFPU,DOUBLE
// RUN: %clang --target=sh-unknown-elf -m5-32media-nofpu -dM -E -x c /dev/null | FileCheck %s --check-prefixes=ALL,LE,SH5MEDIA,SH5NOFPU,NOFPU
// RUN: %clang --target=sheb-unknown-elf -m5-32media-nofpu -dM -E -x c /dev/null | not grep __FMOVD_ENABLED__

// ALL-DAG: #define __sh__ 1
// ALL-DAG: #define __USER_LABEL_PREFIX__ _
// ALL-DAG: #define __SIZEOF_POINTER__ 4
// ALL-DAG: #define __SIZEOF_LONG__ 4
// ALL-DAG: #define __SIZEOF_LONG_DOUBLE__ 8
// ALL-DAG: #define __WCHAR_TYPE__ long int
// ALL-DAG: #define __WINT_TYPE__ unsigned int
// ALL-DAG: #define __SH_ATOMIC_MODEL_NONE__ 1
// LE-DAG: #define __LITTLE_ENDIAN__ 1
// LE-DAG: #define __FLOAT_WORD_ORDER__ __ORDER_LITTLE_ENDIAN__
// BE-DAG: #define __BIG_ENDIAN__ 1
// BE-DAG: #define __FLOAT_WORD_ORDER__ __ORDER_BIG_ENDIAN__

// SH5-DAG: #define __SH5__ 32
// SH5-DAG: #define __SHMEDIA__ 0
// SH5NOFPU-DAG: #define __SH4_NOFPU__ 1
// SH5MEDIA-DAG: #define __SH5__ 32
// SH5MEDIA-DAG: #define __SHMEDIA__ 1
// SH5MEDIAFPU-DAG: #define __FMOVD_ENABLED__ 1
// SH1-DAG: #define __SH1__ 1
// SH1-DAG: #define __sh1__ 1
// SH2-DAG: #define __SH2__ 1
// SH2E-DAG: #define __SH2E__ 1
// SH2A-DAG: #define __SH2A__ 1
// SH2A-DAG: #define __SH2A_DOUBLE__ 1
// SH2ASINGLE-DAG: #define __SH2A__ 1
// SH2ASINGLE-DAG: #define __SH2A_SINGLE__ 1
// SH2ASONLY-DAG: #define __SH2A__ 1
// SH2ASONLY-DAG: #define __SH2A_SINGLE_ONLY__ 1
// SH2ANOFPU-DAG: #define __SH2A__ 1
// SH2ANOFPU-DAG: #define __SH2A_NOFPU__ 1
// SH3-DAG: #define __SH3__ 1
// SH3-DAG: #define __sh3__ 1
// SH3E-DAG: #define __SH3E__ 1
// SH4-DAG: #define __SH4__ 1
// SH4AL-DAG: #define __SH4A__ 1
// SH4AL-DAG: #define __SH4_NOFPU__ 1
// SH4NOFPU-DAG: #define __SH4_NOFPU__ 1
// SH4NOFPU-DAG: #define __SH3__ 1
// SH4SINGLE-DAG: #define __SH4_SINGLE__ 1
// SH4SONLY-DAG: #define __SH4_SINGLE_ONLY__ 1
// SH4A-DAG: #define __SH4A__ 1
// SH4A-DAG: #define __SH4__ 1

// NOFPU-DAG: #define __SIZEOF_DOUBLE__ 8
// SONLY-DAG: #define __SH_FPU_ANY__ 1
// SONLY-DAG: #define __SIZEOF_DOUBLE__ 4
// DOUBLE-DAG: #define __SH_FPU_ANY__ 1
// DOUBLE-DAG: #define __SH_FPU_DOUBLE__ 1
// DOUBLE-DAG: #define __SIZEOF_DOUBLE__ 8

// Linux does not put "_" before the C names.
// LINUX: #define __USER_LABEL_PREFIX__ {{$}}
