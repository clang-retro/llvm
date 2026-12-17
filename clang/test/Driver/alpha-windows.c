// REQUIRES: alpha-registered-target
// Check the driver for Windows NT on DEC Alpha with the MinGW toolchain.

// RUN: %clang --target=alpha-pc-windows-gnu -### -o /dev/null %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=MINGW
// MINGW: "-cc1" "-triple" "alpha-pc-windows-gnu"
// MINGW-NOT: "-target-cpu"
// MINGW: "-m" "alphape"

// RUN: %clang --target=alpha-pc-windows-gnu -mcpu=ev56 -### -c %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CPU
// CPU: "-target-cpu" "ev56"

// RUN: %clang --target=alpha-pc-windows-gnu -O2 -### -c %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=OPT
// OPT-NOT: "-mframe-pointer=all"

// RUN: %clang --target=alpha-pc-windows-gnu -### -c %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=NOOPT
// NOOPT: "-mframe-pointer=all"
