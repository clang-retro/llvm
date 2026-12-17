// Check the default CPU and abicalls for Windows NT on MIPS.

// RUN: %clang --target=mipsel-windows-gnu -### -c %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=DEFAULT
// RUN: %clang --target=mipsel-windows-msvc -### -c %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=DEFAULT
// DEFAULT: "-target-cpu" "mips2"
// DEFAULT: "-target-feature" "+noabicalls"
// DEFAULT: "-target-abi" "o32"

// RUN: %clang --target=mipsel-windows-gnu -march=mips32r2 -mabicalls -### \
// RUN:   -c %s 2>&1 | FileCheck %s --check-prefix=OVERRIDE
// OVERRIDE: "-target-cpu" "mips32r2"
// OVERRIDE: "-target-feature" "-noabicalls"
