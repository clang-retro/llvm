// REQUIRES: superh-registered-target

// The GCC -mN options select the CPU and the FPU mode. The last one wins.
// RUN: %clang --target=sh-unknown-elf -m1 -### -c %s 2>&1 | FileCheck %s --check-prefix=M1
// RUN: %clang --target=sh-unknown-elf -m2 -### -c %s 2>&1 | FileCheck %s --check-prefix=M2
// RUN: %clang --target=sh-unknown-elf -m2e -### -c %s 2>&1 | FileCheck %s --check-prefix=M2E
// RUN: %clang --target=sh-unknown-elf -m2a -### -c %s 2>&1 | FileCheck %s --check-prefix=M2A
// RUN: %clang --target=sh-unknown-elf -m2a-nofpu -### -c %s 2>&1 | FileCheck %s --check-prefix=M2ANOFPU
// RUN: %clang --target=sh-unknown-elf -m2a-single -### -c %s 2>&1 | FileCheck %s --check-prefix=M2ASINGLE
// RUN: %clang --target=sh-unknown-elf -m2a-single-only -### -c %s 2>&1 | FileCheck %s --check-prefix=M2ASONLY
// RUN: %clang --target=sh2aeb-unknown-elf -### -c %s 2>&1 | FileCheck %s --check-prefix=M2A
// RUN: %clang --target=sh-unknown-elf -m3 -### -c %s 2>&1 | FileCheck %s --check-prefix=M3
// RUN: %clang --target=sh-unknown-elf -m3e -### -c %s 2>&1 | FileCheck %s --check-prefix=M3E
// RUN: %clang --target=sh-unknown-elf -m4 -### -c %s 2>&1 | FileCheck %s --check-prefix=M4
// RUN: %clang --target=sh-unknown-elf -m4-nofpu -### -c %s 2>&1 | FileCheck %s --check-prefix=M4NOFPU
// RUN: %clang --target=sh-unknown-elf -m4-single -### -c %s 2>&1 | FileCheck %s --check-prefix=M4SINGLE
// RUN: %clang --target=sh-unknown-elf -m4-single-only -### -c %s 2>&1 | FileCheck %s --check-prefix=M4SONLY
// RUN: %clang --target=sh-unknown-elf -m4a -### -c %s 2>&1 | FileCheck %s --check-prefix=M4A
// RUN: %clang --target=sh-unknown-elf -m4a-nofpu -### -c %s 2>&1 | FileCheck %s --check-prefix=M4ANOFPU
// RUN: %clang --target=sh-unknown-elf -m4a-single-only -### -c %s 2>&1 | FileCheck %s --check-prefix=M4ASONLY
// RUN: %clang --target=sh-unknown-elf -m4al -### -c %s 2>&1 | FileCheck %s --check-prefix=M4AL
// RUN: %clang --target=sheb-unknown-elf -mj2 -### -c %s 2>&1 | FileCheck %s --check-prefix=MJ2
// RUN: %clang --target=sh-unknown-elf -m3 -m4 -### -c %s 2>&1 | FileCheck %s --check-prefix=M4
// RUN: %clang --target=sh-unknown-elf -mcpu=sh7750 -### -c %s 2>&1 | FileCheck %s --check-prefix=SH7750
// RUN: %clang --target=sh4-unknown-elf -### -c %s 2>&1 | FileCheck %s --check-prefix=TRIPLE
// RUN: %clang --target=sh4-unknown-elf -mno-fsca -mno-fsrra -### -c %s 2>&1 | FileCheck %s --check-prefix=NOFSCA

// M1: "-target-cpu" "sh1"
// M2: "-target-cpu" "sh2"
// M2E: "-target-cpu" "sh2e"
// M2A: "-target-cpu" "sh2a"
// M2A-NOT: "-target-feature"
// M2ANOFPU: "-target-cpu" "sh2a-nofpu"
// M2ASINGLE: "-target-cpu" "sh2a" "-target-feature" "+fpu-single"
// M2ASONLY: "-target-cpu" "sh2a" "-target-feature" "+fpu-single-only"
// M3: "-target-cpu" "sh3"
// M3E: "-target-cpu" "sh3e"
// M4: "-target-cpu" "sh4"
// M4-NOT: "-target-feature"
// M4NOFPU: "-target-cpu" "sh4-nofpu"
// M4SINGLE: "-target-cpu" "sh4" "-target-feature" "+fpu-single"
// M4SONLY: "-target-cpu" "sh4" "-target-feature" "+fpu-single-only"
// M4A: "-target-cpu" "sh4a"
// M4ANOFPU: "-target-cpu" "sh4a-nofpu"
// M4AL: "-target-cpu" "sh4al-dsp"
// MJ2: "-target-cpu" "j2"
// M4AL-NOT: "-target-feature"
// M4ASONLY: "-target-cpu" "sh4a" "-target-feature" "+fpu-single-only"
// SH7750: "-target-cpu" "sh7750"
// TRIPLE: "-target-cpu" "sh4"
// NOFSCA: "-target-feature" "-fsca" "-target-feature" "-fsrra"

// -mb and -ml select the byte order.
// RUN: %clang --target=sh4-unknown-elf -mb -### -c %s 2>&1 | FileCheck %s --check-prefix=EB
// RUN: %clang --target=sh4eb-unknown-elf -ml -### -c %s 2>&1 | FileCheck %s --check-prefix=EL
// EB: "-triple" "sh4eb-
// EL: "-triple" "sh4el-

// The frame pointer is omitted when the code is optimized.
// RUN: %clang --target=sh4-unknown-elf -O2 -### -c %s 2>&1 | FileCheck %s --check-prefix=FP-O2
// RUN: %clang --target=sh4-unknown-elf -O0 -### -c %s 2>&1 | FileCheck %s --check-prefix=FP-O0
// FP-O2: "-mframe-pointer=none"
// FP-O0: "-mframe-pointer=all"
