// REQUIRES: alpha-registered-target
// RUN: %clang_cc1 -E -dM -triple alpha-pc-windows-gnu -ffreestanding < /dev/null \
// RUN:   | FileCheck %s --check-prefixes=COMMON,MINGW,EV4 \
// RUN:     --implicit-check-not=__alpha_bwx__ --implicit-check-not=__SIZEOF_INT128__ \
// RUN:     --implicit-check-not=WIN64 --implicit-check-not=__MINGW64__
// RUN: %clang_cc1 -E -dM -triple alpha-pc-windows-msvc -ffreestanding < /dev/null \
// RUN:   | FileCheck %s --check-prefixes=COMMON,MSVC,EV4 \
// RUN:     --implicit-check-not=WIN64
// RUN: %clang_cc1 -E -dM -triple alpha-pc-windows-gnu -target-cpu ev56 -ffreestanding < /dev/null \
// RUN:   | FileCheck %s --check-prefixes=EV56 --implicit-check-not=__alpha_fix__
// RUN: %clang_cc1 -E -dM -triple alpha-pc-windows-gnu -target-cpu ev67 -ffreestanding < /dev/null \
// RUN:   | FileCheck %s --check-prefixes=EV67
// As GCC does, the GNU modes do not define "alpha": std::ctype_base::alpha
// uses the name.
// RUN: %clang_cc1 -E -dM -triple alpha-pc-windows-gnu -x c++ -std=gnu++17 -ffreestanding < /dev/null \
// RUN:   | FileCheck %s --check-prefixes=GNU --implicit-check-not="#define alpha "
// RUN: not %clang_cc1 -triple alpha-pc-windows-gnu -target-cpu ev99 %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=BADCPU

// COMMON-DAG: #define _WIN32 1
// COMMON-DAG: #define __alpha 1
// COMMON-DAG: #define __alpha__ 1
// COMMON-DAG: #define __SIZEOF_POINTER__ 4
// COMMON-DAG: #define __SIZEOF_LONG__ 4
// COMMON-DAG: #define __SIZEOF_LONG_DOUBLE__ 8
// COMMON-DAG: #define __SIZE_TYPE__ unsigned int
// COMMON-DAG: #define __WCHAR_TYPE__ unsigned short
// COMMON-DAG: #define __BIGGEST_ALIGNMENT__ 16
// MINGW-DAG: #define _ALPHA_ 1
// MINGW-DAG: #define __MINGW32__ 1
// MSVC-DAG: #define _M_ALPHA 1
// EV4-DAG: #define __alpha_ev4__ 1

// EV56-DAG: #define __alpha_ev5__ 1
// EV56-DAG: #define __alpha_bwx__ 1

// EV67-DAG: #define __alpha_ev6__ 1
// EV67-DAG: #define __alpha_bwx__ 1
// EV67-DAG: #define __alpha_fix__ 1
// EV67-DAG: #define __alpha_cix__ 1
// EV67-DAG: #define __alpha_max__ 1

// GNU: #define __alpha__ 1

// BADCPU: error: unknown target CPU 'ev99'
// BADCPU: note: valid target CPU values are: generic, ev4, ev45, ev5, ev56, pca56, ev6, ev67
