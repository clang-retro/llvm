#!/bin/bash
# Check the SH-5 ABI of clang against GCC 6.5 in the GNU SH-5 simulator, in
# SHcompact mode (-m5-compact) or SHmedia mode (-m5-32media).
#
# For each seed, gen.py makes caller.c and callee.c with 120 functions.
# GCC builds the two files (the reference). clang builds them at -O0 and
# -O2. The script links the objects in each mix (clang caller with GCC
# callee, GCC caller with clang callee, clang with clang), runs each program
# and compares the output with the reference. It does this in the two byte
# orders. All the SHcompact programs use the SHcompact trampolines of
# compiler-rt (superh/sh5_trampolines.S), which clang builds. In SHmedia
# mode, the script also builds fp.c (floating-point arithmetic, conversions
# and compares) and div.c (32-bit and 64-bit divisions) with GCC and clang
# and compares the output.
#
# Environment:
#   CLANG  the clang to test (default: clang in PATH)
#   TOOLS  the folder of build-tools.sh (default: $HOME/sh5-tools)
#   SEEDS  the seeds of gen.py (default: 1 2 3 4 5)
#   OUT    the folder for the build files (default: a temporary folder)
#   MODE   compact or media (default: compact)
set -u
CLANG=${CLANG:-clang}
TOOLS=${TOOLS:-$HOME/sh5-tools}
SEEDS=${SEEDS:-1 2 3 4 5}
HERE=$(cd "$(dirname "$0")" && pwd)
BUILTINS=$HERE/../../../../compiler-rt/lib/builtins
TRAMPOLINES=$BUILTINS/superh/sh5_trampolines.S
OUT=${OUT:-$(mktemp -d)}
MODE=${MODE:-compact}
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
    $EXTRA -o "$d/t.elf" &&
    timeout 60 $RUN "$d/t.elf"
}

# The options and the start-up code of each mode.
case $MODE in
compact) MOPT=-m5-compact; CRT0=crt0.s ;;
media) MOPT=-m5-32media; CRT0=crt0-media.s ;;
*) echo "MODE must be compact or media"; exit 2 ;;
esac

for endian in b l; do
  if [ $endian = b ]; then GF="$MOPT -mb"; T=sheb-unknown-elf
  else GF="$MOPT -ml"; T=sh-unknown-elf; fi
  for seed in $SEEDS; do
    d=$OUT/$MODE$endian$seed
    mkdir -p "$d"
    python3 "$HERE/gen.py" "$d" "$seed"
    EXTRA=
    if [ $MODE = compact ]; then
      EXTRA=$d/trampolines.o
      $CLANG --target=$T -m5-compact -c "$TRAMPOLINES" -o "$EXTRA" || exit 1
    fi
    $GCC $GF -c "$HERE/$CRT0" -o "$d/crt0.o" &&
      $GCC $GF -O2 -c "$HERE/lib.c" -o "$d/lib.o" &&
      $GCC $GF -O2 -c "$d/caller.c" -o "$d/caller.gcc.o" || exit 1
    # GCC 6.5 can stop with an internal error on the SH-5 at -O1 and
    # above. Then the reference callee uses -O0.
    $GCC $GF -O2 -c "$d/callee.c" -o "$d/callee.gcc.o" 2>/dev/null ||
      $GCC $GF -O0 -c "$d/callee.c" -o "$d/callee.gcc.o" || exit 1
    ref=$(link_run "$d" "$d/caller.gcc.o" "$d/callee.gcc.o")
    [ -n "$ref" ] || { echo "FAIL seed $seed $endian: no reference output"; exit 1; }
    for o in -O0 -O2; do
      if ! $CLANG --target=$T $MOPT $o -c "$d/caller.c" -o "$d/caller$o.o" ||
         ! $CLANG --target=$T $MOPT $o -c "$d/callee.c" -o "$d/callee$o.o"; then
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

# The floating-point and division programs (SHmedia mode). The 64-bit
# divisions of div.c call the compiler-rt routines. The GCC program (the
# reference) links the routines that GCC builds, and the clang programs
# link the routines that clang builds, so the test checks the clang code
# of the routines too.
DIVIDERS="divdi3 udivdi3 moddi3 umoddi3 udivmoddi4 clzdi2 ctzdi2 clzsi2 ctzsi2
  ashldi3 lshrdi3"
if [ $MODE = media ]; then
  for endian in b l; do
    if [ $endian = b ]; then GF="$MOPT -mb"; T=sheb-unknown-elf
    else GF="$MOPT -ml"; T=sh-unknown-elf; fi
    d=$OUT/prog$endian
    mkdir -p "$d"
    $GCC $GF -c "$HERE/$CRT0" -o "$d/crt0.o" &&
      $GCC $GF -O2 -c "$HERE/lib.c" -o "$d/lib.o" || exit 1
    GDIV=
    CDIV=
    for f in $DIVIDERS; do
      $GCC $GF -O2 -ffreestanding -c "$BUILTINS/$f.c" -o "$d/$f.gcc.o" &&
        $CLANG --target=$T $MOPT -O2 -ffreestanding -c "$BUILTINS/$f.c" \
          -o "$d/$f.clang.o" || exit 1
      GDIV="$GDIV $d/$f.gcc.o"
      CDIV="$CDIV $d/$f.clang.o"
    done
    for prog in fp div; do
      # -mdiv=fp: GCC divides with the FPU, and does not use the division
      # table of libgcc (the programs do not link libgcc).
      $GCC $GF -O2 -mdiv=fp -fno-math-errno -c "$HERE/$prog.c" \
        -o "$d/$prog.gcc.o" || exit 1
      EXTRA=$GDIV
      ref=$(link_run "$d" "$d/$prog.gcc.o")
      EXTRA=$CDIV
      [ -n "$ref" ] || { echo "FAIL $prog $endian: no reference output"; exit 1; }
      for o in -O0 -O2; do
        if $CLANG --target=$T $MOPT $o -fno-math-errno -c "$HERE/$prog.c" \
             -o "$d/$prog$o.o" &&
           [ "$(link_run "$d" "$d/$prog$o.o")" == "$ref" ]; then
          pass=$((pass + 1))
        else
          echo "FAIL $prog $endian $o"; fail=$((fail + 1))
        fi
      done
    done
  done
fi
echo "pass=$pass fail=$fail"
[ "$fail" -eq 0 ]
