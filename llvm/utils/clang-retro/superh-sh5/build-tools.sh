#!/bin/bash
# Build the GNU reference tools for the SH-5 tests in the folder $1:
#
# - GNU binutils 2.30 (sh64-elf-as, sh64-elf-ld, sh64-elf-objdump). It is
#   the last release with the SH-5.
# - GNU GCC 6.5 (sh64-elf-gcc, C only, no C library). GCC 7 removed the
#   SH-5.
# - The GNU SH-5 simulator from GDB 8.1.1 (run). GDB 10 removed it.
#
# GCC 6.5 has a defect: sh_legitimate_constant_p returns false for all the
# SHmedia constants (GCC 6 inverted the test), so -m5-32media stops with a
# stack overflow at each symbol address. The script changes the "return
# false" of the SHmedia test to "return true", as in GCC 5.
#
# The simulator has a defect: it converts the single-precision FPU
# registers between float and double for each fmov and each arithmetic
# operation in single-precision mode, and it does not initialize the
# conversion functions, so it stops. The script changes the register
# access macros in sim/sh64/cpu.h so that they copy the bits.
#
# The tools are free software (GPL). The script downloads them from
# ftp.gnu.org and checks their SHA-256 sums.
set -eu
PREFIX=$1
WORK=${WORK:-$(mktemp -d)}
JOBS=${JOBS:-$(nproc)}
mkdir -p "$PREFIX"
cd "$WORK"

# Download the archive $1 from URL $2 and check the sum $3.
fetch() {
  [ -f "$1" ] || curl -sSfLO "$2/$1"
  echo "$3  $1" | sha256sum -c -
  tar xf "$1"
}

fetch binutils-2.30.tar.xz https://ftp.gnu.org/gnu/binutils \
  6e46b8aeae2f727a36f0bd9505e405768a72218f1796f0d09757d45209871ae6
fetch gcc-6.5.0.tar.xz https://ftp.gnu.org/gnu/gcc/gcc-6.5.0 \
  7ef1796ce497e89479183702635b14bb7a46b53249209a5e0f999bebf4740945
fetch gdb-8.1.1.tar.xz https://ftp.gnu.org/gnu/gdb \
  97dcc3169bd430270fc29adb65145846a58c1b55cdbb73382a4a89307bdad03c

# The old sources need old C dialects with a current host compiler.
OLDC="-O1 -g0 -fcommon -std=gnu89 -Wno-error -Wno-implicit-function-declaration -Wno-incompatible-pointer-types -Wno-int-conversion"

mkdir -p binutils-build && cd binutils-build
../binutils-2.30/configure --target=sh64-elf --enable-obsolete \
  --prefix="$PREFIX" --disable-nls --disable-werror --disable-gdb \
  --disable-sim --disable-gprof CFLAGS="-O1 -g0 -fcommon -std=gnu99"
make -j"$JOBS" all-binutils all-gas all-ld MAKEINFO=true
make install-binutils install-gas install-ld MAKEINFO=true
cd ..

# Correct the SHmedia constants of GCC 6.5 (see above).
python3 - gcc-6.5.0/gcc/config/sh/sh.c <<'PY'
import sys
p = sys.argv[1]
s = open(p).read()
old = """	  || TARGET_SHMEDIA64))
    return false;"""
assert old in s
s = s.replace(old, """	  || TARGET_SHMEDIA64))
    return true;""")
open(p, 'w').write(s)
PY

mkdir -p gcc-build && cd gcc-build
PATH="$PREFIX/bin:$PATH" ../gcc-6.5.0/configure --target=sh64-elf \
  --prefix="$PREFIX" --enable-languages=c --disable-nls --disable-libssp \
  --disable-multilib --without-headers --with-newlib --disable-shared \
  --disable-threads --disable-bootstrap --disable-werror \
  CFLAGS="-O1 -g0" \
  CXXFLAGS="-O1 -g0 -std=gnu++98 -fpermissive -Wno-narrowing"
PATH="$PREFIX/bin:$PATH" make -j"$JOBS" all-gcc MAKEINFO=true
PATH="$PREFIX/bin:$PATH" make install-gcc MAKEINFO=true
cd ..

# Copy the bits of the single-precision registers (see above).
python3 - gdb-8.1.1/sim/sh64/cpu.h <<'PY'
import sys
p = sys.argv[1]
s = open(p).read()
conv = ('CGEN_CPU_FPU (current_cpu)->ops->fextsfdf (CGEN_CPU_FPU '
        '(current_cpu), FPCONV_DEFAULT, ')
trunc = ('CGEN_CPU_FPU (current_cpu)->ops->ftruncdfsf (CGEN_CPU_FPU '
         '(current_cpu), FPCONV_DEFAULT, (x))')
s = s.replace(conv + 'CPU (h_fr[index]))', '((DF) CPU (h_fr[index]))')
s = s.replace(conv + 'GET_H_FRC (index))', '((DF) GET_H_FRC (index))')
s = s.replace(trunc, '(SF) (x)')
assert 'fextsfdf' not in s and 'ftruncdfsf' not in s, 'cpu.h changed'
open(p, 'w').write(s)
PY

mkdir -p sim-build && cd sim-build
../gdb-8.1.1/configure --target=sh64-elf --enable-obsolete \
  --prefix="$PREFIX" --disable-gdb --disable-nls --disable-werror \
  --enable-sim CFLAGS="$OLDC"
make -j"$JOBS" all-sim MAKEINFO=true
cp sim/sh64/run "$PREFIX/bin/sh64-elf-run"
echo "The SH-5 tools are in $PREFIX/bin."
