// The OS/2 toolchains. 16-bit OS/2 1.x (i8086-pc-os2): NE programs, linked
// as the DOS and Windows ones are, with the libraries in
// <sysroot>/lib/os2/<model>. 32-bit OS/2 2.x and later (i386-pc-os2): ELF
// objects linked into LX programs, with the sysroot in i386-os2.

// RUN: %clang --target=i8086-pc-os2 --sysroot=%S/Inputs/msdos_tree \
// RUN:   -fuse-ld=wlink -### %s 2>&1 | FileCheck %s --check-prefix=NE
// NE:      "-cc1" "-triple" "i8086-pc-os2"
// NE-SAME: "-target-abi" "small"
// NE-NOT:  "-mwindows-prologue
// NE:      "{{.*}}wlink" "format" "os2" "pmcompatible" "option" "quiet" "option" "eliminate" "name" "a.exe"
// NE-SAME: "option" "heapsize=4096" "option" "stack=8192" "option" "protmode"
// NE-SAME: "file" "{{.*}}msdos_tree{{/|\\\\}}lib{{/|\\\\}}os2{{/|\\\\}}small{{/|\\\\}}crt0.obj"
// NE-SAME: "library" "{{.*}}msdos_tree{{/|\\\\}}lib{{/|\\\\}}os2{{/|\\\\}}small{{/|\\\\}}libc.lib"
// NE-SAME: "@{{.*}}msdos_tree{{/|\\\\}}lib{{/|\\\\}}os2{{/|\\\\}}os2.lnk"

// A Presentation Manager program.
// RUN: %clang --target=i8086-pc-os2 --sysroot=%S/Inputs/msdos_tree \
// RUN:   -fuse-ld=wlink -mwindows -mcmodel=large -### %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=NEPM
// NEPM: "format" "os2" "pm"
// NEPM-SAME: "file" "{{.*}}os2{{/|\\\\}}large{{/|\\\\}}crt0.obj"

// A DLL: initialized for each process, with a DGROUP for each, and the
// libraries for code that runs with SS != DS.
// RUN: %clang --target=i8086-pc-os2 --sysroot=%S/Inputs/msdos_tree \
// RUN:   -fuse-ld=wlink -shared -### %s -o MYLIB.DLL 2>&1 \
// RUN:   | FileCheck %s --check-prefix=NEDLL
// NEDLL:      "-cc1" "-triple" "i8086-pc-os2"
// NEDLL-SAME: "-mwindows-dll"
// NEDLL:      "format" "os2" "dll" "initinstance" "option"
// NEDLL-NOT:  "stack=
// NEDLL-SAME: "option" "manyautodata" "option" "protmode"
// NEDLL-SAME: "file" "{{.*}}os2{{/|\\\\}}small{{/|\\\\}}libentry.obj"
// NEDLL-SAME: "library" "{{.*}}os2{{/|\\\\}}small{{/|\\\\}}dll{{/|\\\\}}libc.lib"

// omf-ld is the default linker for 16-bit programs (also -fuse-ld=lld).
// RUN: %clang --target=i8086-pc-os2 --sysroot=%S/Inputs/msdos_tree \
// RUN:   -fuse-ld=lld -mwindows -### %s 2>&1 | FileCheck %s --check-prefix=NELLD
// RUN: %clang --target=i8086-pc-os2 --sysroot=%S/Inputs/msdos_tree \
// RUN:   -mwindows -### %s 2>&1 | FileCheck %s --check-prefix=NELLD
// NELLD: "{{.*}}omf-ld{{(\.exe)?}}" "--format=os2" "--app-type=pm" "--heap=4096" "--stack=8192" "--protmode"
// NELLD-SAME: "@{{.*}}os2{{/|\\\\}}os2.lnk"
// RUN: %clang --target=i8086-pc-os2 --sysroot=%S/Inputs/msdos_tree \
// RUN:   -fuse-ld=lld -shared -### %s -o MYLIB.DLL 2>&1 \
// RUN:   | FileCheck %s --check-prefix=NEDLLLLD
// NEDLLLLD:      "--format=os2" "--dll" "--init-instance" "--multiple-data" "--heap=4096" "--protmode"
// NEDLLLLD-NOT:  "--stack
// NEDLLLLD-SAME: "{{.*}}os2{{/|\\\\}}small{{/|\\\\}}libentry.obj"
// NEDLLLLD-SAME: "{{.*}}os2{{/|\\\\}}small{{/|\\\\}}dll{{/|\\\\}}libc.lib"

// Protected mode has no segment arithmetic, so no tiny or huge model.
// RUN: not %clang --target=i8086-pc-os2 -mcmodel=huge -### -c %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=HUGE
// HUGE: error: unsupported argument 'huge' to option '-mcmodel=' for target 'i8086-pc-os2'

// C++ has no exceptions or RTTI by default on 16-bit OS/2.
// RUN: %clangxx --target=i8086-pc-os2 -### -c -x c++ %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CXX16
// CXX16: "-cc1"
// CXX16-NOT: "-fcxx-exceptions"
// CXX16-SAME: "-fno-rtti"

// RUN: %clang --target=i386-pc-os2 --sysroot=%S/Inputs/os2_tree \
// RUN:   -fuse-ld=wlink -### %s 2>&1 | FileCheck %s --check-prefix=LX
// LX:      "-cc1" "-triple" "i386-pc-os2"
// LX-SAME: "-target-cpu" "i386"
// LX-SAME: "-internal-isystem" "{{.*}}os2_tree{{/|\\\\}}include"
// LX:      "{{.*}}wlink" "format" "os2" "lx" "pmcompatible" "option" "quiet" "option" "eliminate" "name" "a.exe"
// LX-SAME: "option" "stack=65536"
// LX-SAME: "file" "{{.*}}os2_tree{{/|\\\\}}lib{{/|\\\\}}crt0.o" "option" "start=_start"
// LX-SAME: "library" "{{.*}}os2_tree{{/|\\\\}}lib{{/|\\\\}}libos2.a"
// LX-SAME: "library" "{{.*}}os2_tree{{/|\\\\}}lib{{/|\\\\}}libc.a"
// LX-SAME: "library" "{{.*}}os2_tree{{/|\\\\}}lib{{/|\\\\}}libclang_rt.builtins.a"
// LX-SAME: "@{{.*}}os2_tree{{/|\\\\}}lib{{/|\\\\}}os2.lnk"

// RUN: %clang --target=i386-pc-os2 --sysroot=%S/Inputs/os2_tree \
// RUN:   -fuse-ld=wlink -mwindows -### %s 2>&1 | FileCheck %s --check-prefix=LXPM
// LXPM: "format" "os2" "lx" "pm"

// A DLL.
// RUN: %clang --target=i386-pc-os2 --sysroot=%S/Inputs/os2_tree \
// RUN:   -fuse-ld=wlink -shared -### %s -o MYLIB.DLL 2>&1 \
// RUN:   | FileCheck %s --check-prefix=LXDLL
// LXDLL: "format" "os2" "lx" "dll" "initinstance" "terminstance"
// LXDLL-NOT: "stack=
// LXDLL-SAME: "segment" "type" "data" "nonshared"
// LXDLL-SAME: "file" "{{.*}}dllcrt0.o" "option" "start=_dll_start"

// Code is not position-independent.
// RUN: %clang --target=i386-pc-os2 -fPIC -### -c %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=NOPIC
// NOPIC-NOT: "-pic-level"

// The CPU of the arch name, without SSE.
// RUN: %clang --target=i686-pc-os2 -### -c %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=I686
// I686: "-target-cpu" "pentiumpro"

// 32-bit C++ has exceptions, unwound through SjLj function contexts, and
// __thread variables use emulated TLS.
// RUN: %clangxx --target=i386-pc-os2 -### -c -x c++ %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CXX32
// CXX32: "-cc1"
// CXX32-SAME: "-femulated-tls"
// CXX32-SAME: "-fcxx-exceptions"
// CXX32-SAME: "-exception-model=sjlj"

// libstdc++ (-stdlib=libstdc++): the headers of the newest GCC version in
// lib/gcc/i386-os2, and libstdc++.a with the SjLj unwinder.
// RUN: %clangxx --target=i386-pc-os2 --sysroot=%S/Inputs/os2_tree \
// RUN:   -stdlib=libstdc++ -fuse-ld=wlink -### -x c++ %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=LIBSTDCXX
// LIBSTDCXX:      "-cc1"
// LIBSTDCXX-NOT:  "{{.*}}c++{{/|\\\\}}v1"
// LIBSTDCXX-SAME: "-internal-isystem" "{{.*}}os2_tree{{/|\\\\}}include{{/|\\\\}}c++{{/|\\\\}}15.2.0"
// LIBSTDCXX-SAME: "-internal-isystem" "{{.*}}os2_tree{{/|\\\\}}include{{/|\\\\}}c++{{/|\\\\}}15.2.0{{/|\\\\}}i386-os2"
// LIBSTDCXX-SAME: "-internal-isystem" "{{.*}}os2_tree{{/|\\\\}}include{{/|\\\\}}c++{{/|\\\\}}15.2.0{{/|\\\\}}backward"
// LIBSTDCXX:      "{{.*}}wlink"
// LIBSTDCXX-SAME: "library" "{{.*}}os2_tree{{/|\\\\}}lib{{/|\\\\}}gcc{{/|\\\\}}i386-os2{{/|\\\\}}15.2.0{{/|\\\\}}libstdc++.a"
// LIBSTDCXX-SAME: "library" "{{.*}}os2_tree{{/|\\\\}}lib{{/|\\\\}}libunwind.a"
// LIBSTDCXX-SAME: "library" "{{.*}}os2_tree{{/|\\\\}}lib{{/|\\\\}}libos2.a"

// libc++ stays the default.
// RUN: %clangxx --target=i386-pc-os2 --sysroot=%S/Inputs/os2_tree \
// RUN:   -fuse-ld=wlink -### -x c++ %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=LIBCXX
// LIBCXX:     "-internal-isystem" "{{.*}}os2_tree{{/|\\\\}}include{{/|\\\\}}c++{{/|\\\\}}v1"
// LIBCXX:     "{{.*}}wlink"
// LIBCXX-NOT: libstdc++.a
// LIBCXX-SAME: "library" "{{.*}}os2_tree{{/|\\\\}}lib{{/|\\\\}}libunwind.a"

// The LLVM linker links LX programs and DLLs from ELF objects.
// RUN: %clang --target=i386-pc-os2 --sysroot=%S/Inputs/os2_tree \
// RUN:   -fuse-ld=lld -### %s 2>&1 | FileCheck %s --check-prefix=LXLLD
// LXLLD:      "{{.*}}omf-ld{{(.exe)?}}" "--format=lx" "--gc-sections" "-o" "a.exe"
// LXLLD-SAME: "--app-type=compatible" "--stack=65536"
// LXLLD-SAME: "{{.*}}os2_tree{{/|\\\\}}lib{{/|\\\\}}crt0.o" "--entry=_start"
// LXLLD-SAME: "{{.*}}os2_tree{{/|\\\\}}lib{{/|\\\\}}libos2.a"
// LXLLD-SAME: "{{.*}}os2_tree{{/|\\\\}}lib{{/|\\\\}}libc.a"
// LXLLD-SAME: "{{.*}}os2_tree{{/|\\\\}}lib{{/|\\\\}}libclang_rt.builtins.a"
// LXLLD-SAME: "@{{.*}}os2_tree{{/|\\\\}}lib{{/|\\\\}}os2.lnk"

// RUN: %clang --target=i386-pc-os2 --sysroot=%S/Inputs/os2_tree \
// RUN:   -fuse-ld=lld -mwindows -### %s 2>&1 | FileCheck %s --check-prefix=LXLLDPM
// LXLLDPM: "--format=lx" {{.*}}"--app-type=pm"

// RUN: %clang --target=i386-pc-os2 --sysroot=%S/Inputs/os2_tree \
// RUN:   -fuse-ld=lld -shared -o X.DLL -### %s 2>&1 | FileCheck %s --check-prefix=LXLLDDLL
// LXLLDDLL:      "--format=lx" "--gc-sections" "-o" "X.DLL" "--dll" "--init-instance" "--term-instance"
// LXLLDDLL-SAME: "--segment-flags=data:nonshared"
// LXLLDDLL-SAME: "dllcrt0.o" "--entry=_dll_start"
