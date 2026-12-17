// REQUIRES: superh-registered-target
// RUN: %clang --target=sh4el-unknown-elf -dM -E -x c /dev/null | FileCheck %s --check-prefix=LE
// RUN: %clang --target=sh4eb-unknown-elf -dM -E -x c /dev/null | FileCheck %s --check-prefix=BE

// LE-DAG: #define __SH__ 1
// LE-DAG: #define __LITTLE_ENDIAN__ 1
// LE-DAG: #define __SIZEOF_POINTER__ 4
// LE-DAG: #define __SIZEOF_LONG__ 4

// BE-DAG: #define __SH__ 1
// BE-DAG: #define __BIG_ENDIAN__ 1
