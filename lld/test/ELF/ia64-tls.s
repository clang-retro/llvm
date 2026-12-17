# REQUIRES: ia64
## TLS in a static executable. The thread pointer (r13) points to a 16-byte
## TCB, and the TLS block follows it (TLS variant 1). The output is the same
## as with GNU ld.
# RUN: llvm-mc -filetype=obj -triple=ia64-unknown-linux-gnu %s -o %t.o
# RUN: ld.lld %t.o -o %t
# RUN: llvm-readelf -S -l %t | FileCheck %s
# RUN: llvm-objdump -s -j .text -j .got %t | FileCheck --check-prefix=HEX %s

# CHECK: .got PROGBITS 60000000000101b8 {{.*}} 000018 00 WA
# CHECK: TLS  0x0001b0 0x60000000000101b0 0x60000000000101b0 0x000008 0x000010 R 0x8

## gp is the start of .got. The GOT has the module and the offset of a
## (General Dynamic) at gp + 0 and gp + 8, and the TP offset of b (Initial
## Exec) at gp + 0x10.
# HEX:      Contents of section .text:
## adds r2 = 0x18, r13 (R_IA64_TPREL14), addl r3 = 0x10 (R_IA64_LTOFF_TPREL22),
## addl r4 = 0 (R_IA64_LTOFF_DTPMOD22)
# HEX-NEXT: 4000000000000190 0010601a 00213080 04004880 00080090
## addl r5 = 8 (R_IA64_LTOFF_DTPREL22), addl r6 = 8 (R_IA64_DTPREL22)
# HEX-NEXT: 40000000000001a0 01282002 00246040 00004800 00000400
# HEX:      Contents of section .got:
# HEX-NEXT: 60000000000101b8 01000000 00000000 00000000 00000000
# HEX-NEXT: 60000000000101c8 18000000 00000000

.text
.global _start
_start:
{ .mii
  adds r2 = @tprel(b#), r13
  addl r3 = @ltoff(@tprel(b#)), r1
  addl r4 = @ltoff(@dtpmod(a#)), r1
}
{ .mii
  addl r5 = @ltoff(@dtprel(a#)), r1
  addl r6 = @dtprel(b#), r0
  nop.i 0
}
.section .tdata,"awT",@progbits
a: data8 1
.section .tbss,"awT",@nobits
b: .skip 8
