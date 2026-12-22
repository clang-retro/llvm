// REQUIRES: superh-registered-target

// -m5-compact and -m5-compact-nofpu select the SH-5 triple (it has its own
// data layout) and the SH-5 CPU. An option for an older CPU removes the
// SH-5 part of the triple.
// RUN: %clang --target=sheb-unknown-elf -m5-compact -### -c %s 2>&1 | FileCheck %s --check-prefix=M5
// RUN: %clang --target=sh-unknown-elf -m5-compact-nofpu -### -c %s 2>&1 | FileCheck %s --check-prefix=M5NOFPU
// RUN: %clang --target=sh64-unknown-elf -### -c %s 2>&1 | FileCheck %s --check-prefix=SH64
// RUN: %clang --target=sh5eb-unknown-elf -m4 -### -c %s 2>&1 | FileCheck %s --check-prefix=M4
// RUN: %clang --target=sheb-unknown-elf -m4 -m5-compact -### -c %s 2>&1 | FileCheck %s --check-prefix=M5

// -m5-32media and -m5-32media-nofpu select the same triples and CPUs, and
// add the SHmedia feature.
// RUN: %clang --target=sheb-unknown-elf -m5-32media -### -c %s 2>&1 | FileCheck %s --check-prefix=MEDIA
// RUN: %clang --target=sh-unknown-elf -m5-32media-nofpu -### -c %s 2>&1 | FileCheck %s --check-prefix=MEDIANOFPU
// RUN: %clang --target=sheb-unknown-elf -m5-32media -m4 -### -c %s 2>&1 | FileCheck %s --check-prefix=M4

// M5: "-triple" "sh5eb-unknown-unknown-elf"
// M5-SAME: "-target-cpu" "sh5"
// M5NOFPU: "-triple" "sh5el-unknown-unknown-elf"
// M5NOFPU-SAME: "-target-cpu" "sh5-nofpu"
// SH64: "-triple" "sh64-unknown-unknown-elf"
// SH64-SAME: "-target-cpu" "sh5"
// M4: "-triple" "sheb-unknown-unknown-elf"
// M4-SAME: "-target-cpu" "sh4"
// MEDIA: "-triple" "sh5eb-unknown-unknown-elf"
// MEDIA-SAME: "-target-cpu" "sh5"
// MEDIA-SAME: "-target-feature" "+shmedia"
// MEDIANOFPU: "-triple" "sh5el-unknown-unknown-elf"
// MEDIANOFPU-SAME: "-target-cpu" "sh5-nofpu"
// MEDIANOFPU-SAME: "-target-feature" "+shmedia"
