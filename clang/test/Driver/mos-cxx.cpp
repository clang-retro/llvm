// The MOS toolchain uses libc++ and libc++abi. C++ exceptions are off by
// default, because the 6502 has no unwinder. With --sysroot, the driver adds
// the libc++ headers before the C headers of the sysroot.

// RUN: %clangxx --target=mos -### %s 2>&1 \
// RUN:   | FileCheck --check-prefix=LINK %s
// LINK: "-lc++" "-lc++abi"

// RUN: %clang --target=mos -### %s 2>&1 \
// RUN:   | FileCheck --check-prefix=CLINK %s
// CLINK-NOT: "-lc++"

// RUN: %clangxx --target=mos -nostdlib++ -### %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NOSTDLIBXX %s
// NOSTDLIBXX-NOT: "-lc++"

// RUN: %clangxx --target=mos -### -c %s 2>&1 \
// RUN:   | FileCheck --check-prefix=EXC %s
// EXC-NOT: "-fcxx-exceptions"
// EXC-NOT: "-fexceptions"

// RUN: %clangxx --target=mos -fexceptions -### -c %s 2>&1 \
// RUN:   | FileCheck --check-prefix=EXC-ON %s
// EXC-ON: "-fcxx-exceptions"

// RUN: %clangxx --target=mos --sysroot=%S/Inputs/basic_cross_linux_tree -### \
// RUN:   -c %s 2>&1 | FileCheck --check-prefix=INC %s
// INC: "-internal-isystem" "{{.*}}basic_cross_linux_tree{{/|\\\\}}include{{/|\\\\}}c++{{/|\\\\}}v1"
// INC: "-internal-isystem" "{{.*}}basic_cross_linux_tree{{/|\\\\}}include"

// RUN: %clangxx --target=mos --sysroot=%S/Inputs/basic_cross_linux_tree \
// RUN:   -nostdinc++ -### -c %s 2>&1 | FileCheck --check-prefix=NOINCXX %s
// NOINCXX-NOT: "{{.*}}include{{/|\\\\}}c++{{/|\\\\}}v1"
