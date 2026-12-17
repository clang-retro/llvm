# REQUIRES: ia64
## An @ltoff relocation needs a linkage table entry with the value of the
## symbol plus the addend. The compiler refers to constants in mergeable
## sections with a section symbol and an addend. Each pair of a symbol and an
## addend gets one entry; the same pair uses the same entry.
# RUN: llvm-mc -filetype=obj -triple=ia64-unknown-linux-gnu %s -o %t.o
# RUN: ld.lld %t.o -o %t
# RUN: llvm-readelf -S -x .got %t | FileCheck %s

# CHECK: .rodata PROGBITS 4000000000000158 {{.*}} 000010 08 AM
# CHECK: .got    PROGBITS 6000000000010190 {{.*}} 000018 00 WA

## The entries: cst1 + 8 (the 7), cst1 and cst2 (also the 7).
# CHECK:      Hex dump of section '.got':
# CHECK-NEXT: 0x6000000000010190 60010000 00000040 58010000 00000040
# CHECK-NEXT: 0x60000000000101a0 60010000 00000040

.text
.global _start
_start:
{ .mii
  addl r2 = @ltoff(cst1 + 8), r1
  addl r3 = @ltoff(cst1), r1
  addl r4 = @ltoff(cst1 + 8), r1
}
{ .mii
  addl r5 = @ltoff(cst2), r1
  nop.i 0
  nop.i 0
}

## The second section has a copy of 7: the two copies merge, and the entry
## of cst2 has the address of the 7 in the first section.
.section .rodata.cst8,"aM",@progbits,8
cst1:
data8 5
data8 7
.section .rodata.cst8,"aM",@progbits,8,unique,1
cst2:
data8 7
