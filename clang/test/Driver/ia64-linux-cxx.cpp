// Linux on IA-64 uses the SDK's sysroot (picolibc, no GCC installation): the
// C++ library is libc++, with libc++abi and libunwind in libc++.a.
// RUN: %clangxx --target=ia64-unknown-linux-gnu -static -### %s 2>&1 \
// RUN:   | FileCheck %s
// CHECK: "-lc++"
// CHECK-NOT: "-lstdc++"
