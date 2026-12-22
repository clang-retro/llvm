// The Game Boy (sm83-none-elf) uses the bare-metal toolchain: lld, the
// sysroot's lib directory, -lc and the compiler-rt builtins.

// RUN: %clang -### --target=sm83-none-elf --sysroot=%S/Inputs/basic_baremetal_tree \
// RUN:   -fuse-ld=lld %s 2>&1 | FileCheck %s
// CHECK: "-cc1" "-triple" "sm83-unknown-none-elf"
// CHECK: ld.lld
// CHECK-SAME: "-lc"
