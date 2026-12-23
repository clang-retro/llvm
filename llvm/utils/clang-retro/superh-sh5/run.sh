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
# compiler-rt (superh/sh5_trampolines.S), which clang builds. MODE=mixed
# links an SHmedia caller with an SHcompact callee, and the reverse.
# MODE=nofpu uses SHmedia code with no FPU (-m5-32media-nofpu), which calls
# the soft-float routines of compiler-rt. In SHmedia mode (with and with no
# FPU), the script also builds fp.c (floating-point arithmetic, conversions
# and compares) and div.c (32-bit and 64-bit divisions) with GCC and clang
# and compares the output.
#
# Environment:
#   CLANG  the clang to test (default: clang in PATH)
#   TOOLS  the folder of build-tools.sh (default: $HOME/sh5-tools)
#   SEEDS  the seeds of gen.py (default: 1 2 3 4 5)
#   OUT    the folder for the build files (default: a temporary folder)
#   MODE   compact, media, nofpu or mixed (default: compact)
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

# The compiler-rt routines that the SHmedia programs call: the 64-bit
# divisions, and with no FPU also the 32-bit divisions and the soft-float
# routines (sqrt.c is a sqrt for fp.c). build_rt builds them in the folder
# $1 with GCC (GRT, for the reference programs) and with clang (CRT, for
# the programs with a clang object), so the test checks the clang code of
# the routines too.
DIVIDERS="divdi3 udivdi3 moddi3 umoddi3 udivmoddi4 clzdi2 ctzdi2 clzsi2 ctzsi2
  ashldi3 lshrdi3"
SOFTFLOAT="adddf3 addsf3 subdf3 subsf3 muldf3 mulsf3 divdf3 divsf3
  comparedf2 comparesf2 extendsfdf2 truncdfsf2 fixdfsi fixsfsi fixdfdi fixsfdi
  fixunsdfsi fixunssfsi fixunsdfdi fixunssfdi floatsidf floatsisf floatdidf
  floatdisf floatunsidf floatunsisf floatundidf floatundisf fp_mode
  superh/shmedia_divsi3"
build_rt() {
  local d=$1 f src
  GRT=
  CRT=
  case $MODE in
  media) RTSRC=$DIVIDERS ;;
  nofpu) RTSRC="$DIVIDERS $SOFTFLOAT sqrt" ;;
  *) return 0 ;;
  esac
  mkdir -p "$d"
  for f in $RTSRC; do
    src=$BUILTINS/$f.c
    [ $f = sqrt ] && src=$HERE/sqrt.c
    [ -f "$src" ] || src=$BUILTINS/$f.S
    $GCC $GF $DIVOPT -O2 -ffreestanding -c "$src" -o "$d/${f##*/}.gcc.o" &&
      $CLANG --target=$T $MOPT -O2 -ffreestanding -c "$src" \
        -o "$d/${f##*/}.clang.o" || exit 1
    GRT="$GRT $d/${f##*/}.gcc.o"
    CRT="$CRT $d/${f##*/}.clang.o"
  done
}

# The options and the start-up code of each mode. DIVOPT is the GCC
# division option of the SHmedia modes. The programs do not link libgcc, so
# GCC must not use its division table: with the FPU, GCC divides with the
# FPU (-mdiv=fp); with no FPU, it calls __udivsi3 and __sdivsi3_1
# (-mdiv=call), which superh/shmedia_divsi3.S supplies.
DIVOPT=
case $MODE in
compact) MOPT=-m5-compact; CRT0=crt0.s ;;
media) MOPT=-m5-32media; CRT0=crt0-media.s; DIVOPT=-mdiv=fp ;;
nofpu) MOPT=-m5-32media-nofpu; CRT0=crt0-media.s; DIVOPT=-mdiv=call ;;
# Calls between the modes: the reference is the SHcompact GCC program, and
# each test program has one side in SHmedia mode.
mixed) MOPT=-m5-compact; CRT0=crt0.s ;;
*) echo "MODE must be compact, media, nofpu or mixed"; exit 2 ;;
esac

for endian in b l; do
  if [ $endian = b ]; then GF="$MOPT -mb"; T=sheb-unknown-elf
  else GF="$MOPT -ml"; T=sh-unknown-elf; fi
  build_rt "$OUT/rt$endian"
  for seed in $SEEDS; do
    d=$OUT/$MODE$endian$seed
    mkdir -p "$d"
    python3 "$HERE/gen.py" "$d" "$seed"
    TR=
    if [ $MODE = compact ] || [ $MODE = mixed ]; then
      TR=$d/trampolines.o
      $CLANG --target=$T -m5-compact -c "$TRAMPOLINES" -o "$TR" || exit 1
    fi
    $GCC $GF -c "$HERE/$CRT0" -o "$d/crt0.o" &&
      $GCC $GF -O2 -c "$HERE/lib.c" -o "$d/lib.o" &&
      $GCC $GF -O2 -c "$d/caller.c" -o "$d/caller.gcc.o" || exit 1
    # GCC 6.5 can stop with an internal error on the SH-5 at -O1 and
    # above. Then the reference callee uses -O0.
    $GCC $GF -O2 -c "$d/callee.c" -o "$d/callee.gcc.o" 2>/dev/null ||
      $GCC $GF -O0 -c "$d/callee.c" -o "$d/callee.gcc.o" || exit 1
    EXTRA="$TR $GRT"
    ref=$(link_run "$d" "$d/caller.gcc.o" "$d/callee.gcc.o")
    EXTRA="$TR $CRT"
    [ -n "$ref" ] || { echo "FAIL seed $seed $endian: no reference output"; exit 1; }
    for o in -O0 -O2; do
      if ! $CLANG --target=$T $MOPT $o -c "$d/caller.c" -o "$d/caller$o.o" ||
         ! $CLANG --target=$T $MOPT $o -c "$d/callee.c" -o "$d/callee$o.o"; then
        echo "FAIL seed $seed $endian $o (compile)"; fail=$((fail + 1)); continue
      fi
      MIXES="caller$o callee.gcc|caller.gcc callee$o|caller$o callee$o"
      if [ $MODE = mixed ]; then
        if ! $CLANG --target=$T -m5-32media $o -c "$d/caller.c" \
               -o "$d/callerM$o.o" ||
           ! $CLANG --target=$T -m5-32media $o -c "$d/callee.c" \
               -o "$d/calleeM$o.o"; then
          echo "FAIL seed $seed $endian $o (compile)"; fail=$((fail + 1))
          continue
        fi
        MIXES="callerM$o callee$o|caller$o calleeM$o|callerM$o callee.gcc|caller.gcc calleeM$o"
      fi
      IFS='|' read -ra MIXLIST <<< "$MIXES"
      for mix in "${MIXLIST[@]}"; do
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

# Function pointers between the modes (MODE=mixed): ptr-main.c in one mode
# and ptr-lib.c in the other.
if [ $MODE = mixed ]; then
  for endian in b l; do
    if [ $endian = b ]; then GF="$MOPT -mb"; T=sheb-unknown-elf
    else GF="$MOPT -ml"; T=sh-unknown-elf; fi
    d=$OUT/ptr$endian
    mkdir -p "$d"
    EXTRA=$d/trampolines.o
    $CLANG --target=$T -m5-compact -c "$TRAMPOLINES" -o "$EXTRA" &&
      $GCC $GF -c "$HERE/$CRT0" -o "$d/crt0.o" &&
      $GCC $GF -O2 -c "$HERE/lib.c" -o "$d/lib.o" &&
      $GCC $GF -O2 -c "$HERE/ptr-main.c" -o "$d/main.gcc.o" &&
      $GCC $GF -O2 -c "$HERE/ptr-lib.c" -o "$d/lib2.gcc.o" || exit 1
    ref=$(link_run "$d" "$d/main.gcc.o" "$d/lib2.gcc.o")
    [ -n "$ref" ] || { echo "FAIL ptr $endian: no reference output"; exit 1; }
    for o in -O0 -O2; do
      for m in -m5-32media -m5-compact; do
        $CLANG --target=$T $m $o -c "$HERE/ptr-main.c" -o "$d/main$m$o.o" &&
          $CLANG --target=$T $m $o -c "$HERE/ptr-lib.c" -o "$d/lib2$m$o.o" ||
          exit 1
      done
      for mix in "main-m5-32media$o lib2-m5-compact$o" \
                 "main-m5-compact$o lib2-m5-32media$o"; do
        set -- $mix
        if [ "$(link_run "$d" "$d/$1.o" "$d/$2.o")" == "$ref" ]; then
          pass=$((pass + 1))
        else
          echo "FAIL ptr $endian: $mix"; fail=$((fail + 1))
        fi
      done
    done
  done
fi

# The floating-point and division programs (SHmedia mode, with and with
# no FPU). The reference is the GCC program, linked with the GCC objects of
# the compiler-rt routines.
if [ $MODE = media ] || [ $MODE = nofpu ]; then
  for endian in b l; do
    if [ $endian = b ]; then GF="$MOPT -mb"; T=sheb-unknown-elf
    else GF="$MOPT -ml"; T=sh-unknown-elf; fi
    d=$OUT/prog$endian
    mkdir -p "$d"
    $GCC $GF -c "$HERE/$CRT0" -o "$d/crt0.o" &&
      $GCC $GF -O2 -c "$HERE/lib.c" -o "$d/lib.o" || exit 1
    build_rt "$OUT/rt$endian"
    for prog in fp div; do
      $GCC $GF $DIVOPT -O2 -fno-math-errno -c "$HERE/$prog.c" \
        -o "$d/$prog.gcc.o" || exit 1
      EXTRA=$GRT
      ref=$(link_run "$d" "$d/$prog.gcc.o")
      EXTRA=$CRT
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
