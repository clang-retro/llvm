// The Windows CE driver: linker options and libraries.

// RUN: %clang -### --target=armv4t-pc-wince5.0-gnu --sysroot=%S/Inputs/basic_cross_linux_tree \
// RUN:   -fuse-ld=lld %s 2>&1 | FileCheck %s --check-prefixes=CHECK,ARM,V50
// RUN: %clang -### --target=armv5te-pc-wince6.0-gnu --sysroot=%S/Inputs/basic_cross_linux_tree \
// RUN:   -fuse-ld=lld -mwindows %s 2>&1 | FileCheck %s --check-prefixes=CHECK,ARM,V60
// RUN: %clang -### --target=armv4t-pc-wince-gnu --sysroot=%S/Inputs/basic_cross_linux_tree \
// RUN:   -fuse-ld=lld %s 2>&1 | FileCheck %s --check-prefixes=CHECK,ARM,V50
// RUN: %clang -### --target=i486-pc-wince5.0-gnu --sysroot=%S/Inputs/basic_cross_linux_tree \
// RUN:   -fuse-ld=lld -shared %s 2>&1 | FileCheck %s --check-prefixes=X86DLL

// ARM: "-cc1" "-triple" "armv{{[45][te]*}}-pc-wince{{[0-9.]*}}-gnu"
// ARM-SAME: "-target-abi" "apcs-gnu"
// ARM-SAME: "-msoft-float"
// ARM-SAME: "-femulated-tls"
// ARM-SAME: "-exception-model=sjlj"
// ARM: "-m" "arm_wince_pe"
// CHECK-SAME: "--subsystem" "windowsce"
// V50-SAME: "--major-subsystem-version" "5" "--minor-subsystem-version" "0"
// V60-SAME: "--major-subsystem-version" "6" "--minor-subsystem-version" "0"
// CHECK-SAME: "--image-base" "0x10000"
// CHECK-SAME: "-lcoredll"
// CHECK-NOT: "-lmsvcrt"
// CHECK-NOT: "-lkernel32"

// X86DLL: "-m" "i386pe"
// X86DLL-SAME: "--subsystem" "windowsce"
// X86DLL-SAME: "-e" "_DllMainCRTStartup"
// X86DLL-NOT: "--image-base" "0x10000"
