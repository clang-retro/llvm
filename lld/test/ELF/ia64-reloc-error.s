# REQUIRES: ia64
## Values that do not fit in their fields are errors. The linker writes the
## sections in parallel, so the order of the errors can change.
# RUN: llvm-mc -filetype=obj -triple=ia64-unknown-linux-gnu %s -o %t.o
# RUN: not ld.lld %t.o --defsym=big14=0x2000 --defsym=big22=-0x200001 \
# RUN:   --defsym=odd=0x4000000000000008 -o /dev/null 2>&1 | FileCheck %s

# CHECK-DAG: error: {{.*}}.text+0x0): relocation R_IA64_IMM14 out of range: 8192 is not in [-8192, 8191]; references 'big14'
# CHECK-DAG: error: {{.*}}.text+0x1): relocation R_IA64_IMM22 out of range: -2097153 is not in [-2097152, 2097151]; references 'big22'
# CHECK-DAG: error: {{.*}}.text+0x12): improper alignment for relocation R_IA64_PCREL21B: 0x{{[0-9A-F]+}}8 is not aligned to 16 bytes
## A descriptor in region 2 does not fit in 32 bits.
# CHECK-DAG: error: {{.*}}:(.data+0x0): relocation R_IA64_FPTR32LSB out of range: {{.*}} is not in [0, 4294967295]; references '@fptr(_start)'

.text
.global _start
.proc _start
_start:
{ .mii
  adds r2 = big14#, r0
  addl r3 = big22#, r0
  nop.i 0
}
{ .mib
  nop.m 0
  nop.i 0
  br.call.sptk.many b0 = odd#
}
.endp _start

.data
data4 @fptr(_start#)
