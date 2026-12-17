#!/bin/bash
# Run the SuperH programs in qemu-sh4 and compare the output with GCC.
#
# single/*.c: each program is built by GCC (the reference) and by clang at
#   -O0 and -O2. The output of the clang build must be the same.
# split/: callee.c and caller.c are built by GCC and by clang, and linked
#   in each mix. This checks that the two compilers use the same ABI.
#
# The script needs sh4-linux-gnu-gcc (with its C library) and qemu-sh4.
# Environment:
#   CLANG    the clang to test (default: clang in PATH)
#   CFLAGS   extra clang options (default: -fno-pic)
#   OUT      the folder for the build files (default: a temporary folder)

set -u
CLANG=${CLANG:-clang}
CFLAGS=${CFLAGS:--fno-pic}
GCC=${GCC:-sh4-linux-gnu-gcc}
QEMU=${QEMU:-qemu-sh4}
SYSROOT=${SYSROOT:-/usr/sh4-linux-gnu}
TRIPLE=${TRIPLE:-sh4-unknown-linux-gnu}
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${OUT:-$(mktemp -d)}
mkdir -p "$OUT"
pass=0
fail=0

# Compile C file $1 with clang to object $2, with the extra options $3.
clang_c() {
  $CLANG --target="$TRIPLE" --sysroot="$SYSROOT" $CFLAGS $3 -c "$1" -o "$2"
}

# Report the result of test $1: the reference output $2, the output $3.
check() {
  if [ "$2" == "$3" ]; then
    pass=$((pass + 1))
  else
    echo "FAIL $1"
    diff <(echo "$2") <(echo "$3") | head -10
    fail=$((fail + 1))
  fi
}

for t in "$HERE"/single/*.c; do
  b=$(basename "$t" .c)
  $GCC -O2 -static "$t" -o "$OUT/$b.gcc" -lm || { echo "FAIL $b (GCC)"; fail=$((fail + 1)); continue; }
  ref=$(timeout 60 $QEMU "$OUT/$b.gcc" 2>&1)
  for o in -O0 -O2; do
    if ! clang_c "$t" "$OUT/$b$o.o" $o || ! $GCC -static "$OUT/$b$o.o" -o "$OUT/$b$o" -lm; then
      echo "FAIL $b $o (build)"; fail=$((fail + 1)); continue
    fi
    check "$b $o" "$ref" "$(timeout 60 $QEMU "$OUT/$b$o" 2>&1)"
  done
done

S="$HERE/split"
$GCC -O2 -c "$S/callee.c" -o "$OUT/callee.gcc.o" && $GCC -O2 -c "$S/caller.c" -o "$OUT/caller.gcc.o" &&
  $GCC -static "$OUT/caller.gcc.o" "$OUT/callee.gcc.o" -o "$OUT/abi.gcc" -lm || exit 1
ref=$(timeout 60 $QEMU "$OUT/abi.gcc" 2>&1)
for o in -O0 -O2; do
  if ! clang_c "$S/callee.c" "$OUT/callee$o.o" $o || ! clang_c "$S/caller.c" "$OUT/caller$o.o" $o; then
    echo "FAIL abi $o (compile)"; fail=$((fail + 1)); continue
  fi
  for mix in "caller$o callee.gcc" "caller.gcc callee$o" "caller$o callee$o"; do
    set -- $mix
    if ! $GCC -static "$OUT/$1.o" "$OUT/$2.o" -o "$OUT/abi" -lm; then
      echo "FAIL abi $mix (link)"; fail=$((fail + 1)); continue
    fi
    check "abi $mix" "$ref" "$(timeout 60 $QEMU "$OUT/abi" 2>&1)"
  done
done

echo "pass=$pass fail=$fail"
[ "$fail" -eq 0 ]
