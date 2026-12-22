#!/bin/bash
# Check the SH-5 SHcompact ABI of clang against GCC 6.5 in the GNU SH-5
# simulator.
#
# For each seed, gen.py makes caller.c and callee.c with 120 functions.
# GCC builds the two files (the reference). clang builds them at -O0 and
# -O2. The script links the objects in each mix (clang caller with GCC
# callee, GCC caller with clang callee, clang with clang), runs each program
# and compares the output with the reference. It does this in the two byte
# orders. All the programs use the SHcompact trampolines of compiler-rt
# (superh/sh5_trampolines.S), which clang builds.
#
# Environment:
#   CLANG  the clang to test (default: clang in PATH)
#   TOOLS  the folder of build-tools.sh (default: $HOME/sh5-tools)
#   SEEDS  the seeds of gen.py (default: 1 2 3 4 5)
#   OUT    the folder for the build files (default: a temporary folder)
set -u
CLANG=${CLANG:-clang}
TOOLS=${TOOLS:-$HOME/sh5-tools}
SEEDS=${SEEDS:-1 2 3 4 5}
HERE=$(cd "$(dirname "$0")" && pwd)
TRAMPOLINES=$HERE/../../../../compiler-rt/lib/builtins/superh/sh5_trampolines.S
OUT=${OUT:-$(mktemp -d)}
GCC=$TOOLS/bin/sh64-elf-gcc
RUN="$TOOLS/bin/sh64-elf-run --memory-size 0x1000000"
export PATH="$TOOLS/bin:$PATH"
pass=0
fail=0

# Link the objects $2... with the start-up code and the output routines of
# the byte order in $1, and run the program. Print its output.
link_run() {
  local d=$1
  shift
  $GCC $GF -nostdlib -Wl,-e,_start "$d/crt0.o" "$d/lib.o" "$@" \
    "$d/trampolines.o" -o "$d/t.elf" &&
    timeout 60 $RUN "$d/t.elf"
}

for endian in b l; do
  if [ $endian = b ]; then GF="-m5-compact -mb"; T=sheb-unknown-elf
  else GF="-m5-compact -ml"; T=sh-unknown-elf; fi
  for seed in $SEEDS; do
    d=$OUT/$endian$seed
    mkdir -p "$d"
    python3 "$HERE/gen.py" "$d" "$seed"
    $GCC $GF -c "$HERE/crt0.s" -o "$d/crt0.o" &&
      $CLANG --target=$T -m5-compact -c "$TRAMPOLINES" -o "$d/trampolines.o" &&
      $GCC $GF -O2 -c "$HERE/lib.c" -o "$d/lib.o" &&
      $GCC $GF -O2 -c "$d/caller.c" -o "$d/caller.gcc.o" || exit 1
    # GCC 6.5 can stop with an internal error on the SH-5 at -O1 and
    # above. Then the reference callee uses -O0.
    $GCC $GF -O2 -c "$d/callee.c" -o "$d/callee.gcc.o" 2>/dev/null ||
      $GCC $GF -O0 -c "$d/callee.c" -o "$d/callee.gcc.o" || exit 1
    ref=$(link_run "$d" "$d/caller.gcc.o" "$d/callee.gcc.o")
    [ -n "$ref" ] || { echo "FAIL seed $seed $endian: no reference output"; exit 1; }
    for o in -O0 -O2; do
      if ! $CLANG --target=$T -m5-compact $o -c "$d/caller.c" -o "$d/caller$o.o" ||
         ! $CLANG --target=$T -m5-compact $o -c "$d/callee.c" -o "$d/callee$o.o"; then
        echo "FAIL seed $seed $endian $o (compile)"; fail=$((fail + 1)); continue
      fi
      for mix in "caller$o callee.gcc" "caller.gcc callee$o" "caller$o callee$o"; do
        set -- $mix
        if [ "$(link_run "$d" "$d/$1.o" "$d/$2.o")" == "$ref" ]; then
          pass=$((pass + 1))
        else
          echo "FAIL seed $seed $endian: $mix"; fail=$((fail + 1))
        fi
      done
    done
  done
done
echo "pass=$pass fail=$fail"
[ "$fail" -eq 0 ]
