// Driver defaults for NeXTSTEP and OPENSTEP on the 68k and the i386:
// static Mach-O programs that ld_classic links.

// RUN: %clang -### -c --target=m68k-next-nextstep3 \
// RUN:   --sysroot=%S/Inputs/nextstep_tree %s 2>&1 | FileCheck %s --check-prefix=CC1-M68K
// CC1-M68K: "-cc1" "-triple" "m68k-next-nextstep3"
// CC1-M68K-SAME: "-mrelocation-model" "static"
// CC1-M68K-SAME: "-target-cpu" "M68030"
// CC1-M68K-SAME: "-internal-isystem" "{{[^"]*}}nextstep_tree{{/|\\\\}}usr{{/|\\\\}}include"
// CC1-M68K-NOT: "-funwind-tables

// RUN: %clang -### -c --target=m68k-next-nextstep3 -mcpu=68040 %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CPU040
// CPU040: "-target-cpu" "M68040"

// OPENSTEP is the same system to clang, and -fPIC is ignored: programs are
// static.
// RUN: %clang -### -c --target=i386-next-openstep4.2 -fPIC %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CC1-I386
// CC1-I386: "-cc1" "-triple" "i386-next-openstep4.2"
// CC1-I386-SAME: "-mrelocation-model" "static"
// CC1-I386-SAME: "-target-cpu" "i486"
// CC1-I386-SAME: "-internal-isystem" "{{[^"]*}}{{/|\\\\}}..{{/|\\\\}}i386-next-nextstep{{/|\\\\}}usr{{/|\\\\}}include"

// Linking runs ld_classic for a static program with "start" (in crt0.o) as
// its entry point, and names libc on both sides of the builtins.
// RUN: %clang -### --target=m68k-next-nextstep3 --sysroot=%S/Inputs/nextstep_tree \
// RUN:   %s -o hello 2>&1 | FileCheck %s --check-prefix=LINK-M68K
// LINK-M68K: "{{[^"]*}}ld_classic{{(.exe)?}}" "-arch" "m68k" "-static" "-e" "start" "-o" "hello"
// LINK-M68K-SAME: "{{[^"]*}}nextstep_tree{{/|\\\\}}usr{{/|\\\\}}lib{{/|\\\\}}crt0.o"
// LINK-M68K-SAME: "-L{{[^"]*}}nextstep_tree{{/|\\\\}}usr{{/|\\\\}}lib"
// LINK-M68K-SAME: "{{[^"]*}}.o" "-lc"
// LINK-M68K-SAME: "{{[^"]*}}nextstep_tree{{/|\\\\}}usr{{/|\\\\}}lib{{/|\\\\}}libclang_rt.builtins.a" "-lc"

// RUN: %clang -### --target=i386-next-nextstep3 --sysroot=%S/Inputs/nextstep_tree \
// RUN:   %s -o hello 2>&1 | FileCheck %s --check-prefix=LINK-I386
// LINK-I386: "{{[^"]*}}ld_classic{{(.exe)?}}" "-arch" "i386" "-static" "-e" "start"

// C++ uses the sysroot's libc++ headers, and links libc++.a (with libc++abi
// and libunwind in it) before libc. The experimental library comes first,
// because ld_classic reads each archive one time.
// RUN: %clangxx -### --target=m68k-next-nextstep3 --sysroot=%S/Inputs/nextstep_tree \
// RUN:   -x c++ %s -o hello 2>&1 | FileCheck %s --check-prefix=CXX
// CXX: "-cc1" "-triple" "m68k-next-nextstep3"
// CXX-SAME: "-internal-isystem" "{{[^"]*}}nextstep_tree{{/|\\\\}}usr{{/|\\\\}}include{{/|\\\\}}c++{{/|\\\\}}v1"
// CXX-SAME: "-fcxx-exceptions" "-fexceptions"
// CXX: "{{[^"]*}}ld_classic{{(.exe)?}}"
// CXX-SAME: "{{[^"]*}}.o" "-lc++" "-lc"
// RUN: %clangxx -### --target=i386-next-nextstep3 --sysroot=%S/Inputs/nextstep_tree \
// RUN:   -fexperimental-library -x c++ %s -o hello 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CXX-EXP
// CXX-EXP: "{{[^"]*}}.o" "-lc++experimental" "-lc++" "-lc"

// Thread-local variables are emulated (__emutls_get_address): NeXTSTEP has
// no thread-local storage.
// RUN: %clang -### -c --target=m68k-next-nextstep3 %s 2>&1 | FileCheck %s --check-prefix=TLS
// RUN: %clang -### -c --target=i386-next-nextstep3 %s 2>&1 | FileCheck %s --check-prefix=TLS
// TLS: "-femulated-tls"

// On the 68020 and later, 32-bit atomic operations are lock-free (CAS).
// RUN: %clang -E -dM --target=m68k-next-nextstep3 -x c /dev/null \
// RUN:   | FileCheck %s --check-prefix=ATOMIC
// ATOMIC: #define __GCC_ATOMIC_INT_LOCK_FREE 2
// RUN: %clang -E -dM --target=m68k-next-nextstep3 -mcpu=68000 -x c /dev/null \
// RUN:   | FileCheck %s --check-prefix=ATOMIC-68000
// ATOMIC-68000: #define __GCC_ATOMIC_INT_LOCK_FREE 1

// -r makes a relocatable object, without the start code or libraries.
// RUN: %clang -### --target=m68k-next-nextstep3 --sysroot=%S/Inputs/nextstep_tree \
// RUN:   -r %s -o part.o 2>&1 | FileCheck %s --check-prefix=RELOC
// RELOC: "{{[^"]*}}ld_classic{{(.exe)?}}" "-arch" "m68k" "-r" "-o" "part.o"
// RELOC-NOT: crt0.o
// RELOC-NOT: "-lc"

// -arch m68k selects the 68k, as in NeXT's cc.
// RUN: %clang -### -c --target=i386-next-nextstep3 -arch m68k %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=ARCH
// ARCH: "-cc1" "-triple" "m68k-next-nextstep3"

// The predefined macros of NeXT's cc.
// RUN: %clang -E -dM --target=m68k-next-nextstep3 -x c /dev/null \
// RUN:   | FileCheck %s --check-prefixes=DEF,DEF-M68K
// RUN: %clang -E -dM --target=i386-next-openstep4.2 -x c /dev/null \
// RUN:   | FileCheck %s --check-prefixes=DEF,DEF-I386
// DEF-M68K: #define __ARCHITECTURE__ "m68k"
// DEF-M68K: #define __BIG_ENDIAN__ 1
// DEF-I386: #define __ARCHITECTURE__ "i386"
// DEF-I386: #define __LITTLE_ENDIAN__ 1
// DEF: #define __MACH__ 1
// DEF: #define __NEXTSTEP__ 3
// DEF: #define __NeXT__ 1
// DEF-NOT: #define __APPLE__

// Objective-C uses NeXT's fragile run time.
// RUN: %clang -### -c --target=m68k-next-nextstep3 -x objective-c %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=OBJC
// RUN: %clang -### -c --target=i386-next-nextstep3 -x objective-c %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=OBJC
// OBJC: "-fobjc-runtime=macosx-fragile-10.0"

// Constant strings (@"...") are NeXT's: objects of NXConstantString, not
// CoreFoundation strings. An option on the command line still wins.
// RUN: %clang -### -c --target=m68k-next-nextstep3 -x objective-c %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CSTR
// CSTR: "-fconstant-string-class" "NXConstantString"
// CSTR: "-fno-constant-cfstrings"
// RUN: %clang -### -c --target=i386-next-nextstep3 -x objective-c \
// RUN:   -fconstant-string-class=MyString -fconstant-cfstrings %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CSTR-USER
// CSTR-USER: "-fconstant-string-class" "MyString"
// CSTR-USER-NOT: "-fno-constant-cfstrings"
