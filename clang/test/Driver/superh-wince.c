// REQUIRES: superh-registered-target

// Windows CE on SuperH: the MinGW toolchain with the CE libraries. The
// machine type of the linker follows the CPU.
// RUN: %clang -### --target=sh4-pc-wince5.0-gnu \
// RUN:   --sysroot=%S/Inputs/basic_cross_linux_tree -fuse-ld=lld %s 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=CHECK,SH4
// RUN: %clang -### --target=sh3-pc-wince5.0-gnu \
// RUN:   --sysroot=%S/Inputs/basic_cross_linux_tree -fuse-ld=lld %s 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=CHECK,SH3
// RUN: %clang -### --target=sh-pc-wince5.0-gnu -c %s 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=GENERIC

// SH4: "-cc1" "-triple" "sh4-pc-wince5.0-gnu"
// SH4-SAME: "-target-cpu" "sh4"
// SH4-SAME: "-target-feature" "+fpu-single"
// SH3: "-cc1" "-triple" "sh3-pc-wince5.0-gnu"
// SH3-SAME: "-target-cpu" "sh3"
// CHECK-SAME: "-exception-model=dwarf"
// SH4: "-m" "sh4pe"
// SH3: "-m" "shpe"
// CHECK-SAME: "--subsystem" "windowsce"
// CHECK-SAME: "--image-base" "0x10000"
// CHECK-SAME: "-lcoredll"

// GENERIC: "-target-cpu" "sh3"
