#!/bin/bash
# Assemble the SH-DSP test program (dsp.s) with llvm-mc and with GNU as,
# for each DSP CPU and each byte order. The .text bytes must be the same.
# Then link each object with main.c and run it in the GNU SuperH simulator.
# The output must agree with expected.txt.
#
# Environment:
#   LLVM_MC  the llvm-mc to test (default: llvm-mc in PATH)
#   GAS      GNU as for sh-elf (default: sh-elf-as)
#   GCC      GCC for sh-elf, used to link (default: sh-elf-gcc)
#   OBJCOPY  GNU objcopy for sh-elf (default: sh-elf-objcopy)
#   SIM      the GNU SuperH simulator (default: sh-elf-run)
#   OUT      the folder for the build files (default: a temporary folder)

set -u
LLVM_MC=${LLVM_MC:-llvm-mc}
GAS=${GAS:-sh-elf-as}
GCC=${GCC:-sh-elf-gcc}
OBJCOPY=${OBJCOPY:-sh-elf-objcopy}
SIM=${SIM:-sh-elf-run}
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${OUT:-$(mktemp -d)}
mkdir -p "$OUT"
expected=$(cat "$HERE/expected.txt")
pass=0
fail=0

# Writes the .text section of the object file $1 to the file $2.
text_of() {
  "$OBJCOPY" -O binary -j .text "$1" "$2"
}

# Tests one CPU ($1: the llvm-mc CPU, $2: the GNU as ISA option) in one byte
# order ($3: big or little).
run_one() {
  local cpu=$1 isa=$2 endian=$3 triple eas egcc name
  if [ "$endian" = big ]; then
    triple=sheb-unknown-elf eas=-big egcc=-mb
  else
    triple=sh-unknown-elf eas=-little egcc=-ml
  fi
  name="$cpu-$endian"
  if ! "$LLVM_MC" -triple="$triple" -mcpu="$cpu" -filetype=obj \
      "$HERE/dsp.s" -o "$OUT/$name-llvm.o" ||
     ! "$GAS" "$eas" "$isa" "$HERE/dsp.s" -o "$OUT/$name-gnu.o"; then
    echo "FAIL $name: the assembly failed"
    fail=$((fail + 1))
    return
  fi
  text_of "$OUT/$name-llvm.o" "$OUT/$name-llvm.bin"
  text_of "$OUT/$name-gnu.o" "$OUT/$name-gnu.bin"
  if ! cmp -s "$OUT/$name-llvm.bin" "$OUT/$name-gnu.bin"; then
    echo "FAIL $name: the .text bytes are not the same as GNU as"
    fail=$((fail + 1))
    return
  fi
  local got
  "$GCC" "$egcc" -m2 "$HERE/main.c" "$OUT/$name-llvm.o" -o "$OUT/$name.elf" &&
    got=$("$SIM" "$OUT/$name.elf")
  if [ "${got:-}" = "$expected" ]; then
    echo "PASS $name"
    pass=$((pass + 1))
  else
    echo "FAIL $name: got '${got:-}', expected '$expected'"
    fail=$((fail + 1))
  fi
}

for endian in big little; do
  run_one sh-dsp -dsp "$endian"
  run_one sh3-dsp -dsp "$endian"
  run_one sh4al-dsp -isa=sh4al-dsp "$endian"
done
echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
