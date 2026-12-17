# REQUIRES: ia64
## The relocations of a static IA-64 executable. An instruction relocation
## changes a field of one slot of a 16-byte bundle. The checks of .text give
## the bundles in hexadecimal; the comments give the values in the fields.
# RUN: llvm-mc -filetype=obj -triple=ia64-unknown-linux-gnu %s -o %t.o
# RUN: ld.lld %t.o --defsym=abs64=0x123456789abcdef0 --defsym=abs14=-0x2000 \
# RUN:   --defsym=abs22=0x1fffff -o %t
# RUN: llvm-readelf -S -l -s %t | FileCheck %s
# RUN: llvm-objdump -s %t | FileCheck --check-prefix=HEX %s

## The read-only data and the code are in one segment in region 2, as with
## GNU ld. The data is in region 3.
# CHECK:      .rodata PROGBITS 4000000000000190
# CHECK-NEXT: .opd    PROGBITS 40000000000001a8 {{.*}} 000010 00 A
# CHECK-NEXT: .text   PROGBITS 40000000000001c0
# CHECK-NEXT: .got    PROGBITS 6000000000010220 {{.*}} 000018 00 WA
# CHECK:      .data   PROGBITS 6000000000020238

# CHECK: Entry point 0x40000000000001c0
# CHECK: LOAD 0x000000 0x4000000000000000 {{.*}} R E 0x10000
# CHECK: LOAD 0x000220 0x6000000000010220 {{.*}} RW  0x10000
# CHECK: LOAD 0x000238 0x6000000000020238 {{.*}} RW  0x10000

# CHECK: 6000000000010238 0 NOTYPE LOCAL HIDDEN {{.*}} __gp
# CHECK: 4000000000000210 16 FUNC GLOBAL DEFAULT {{.*}} fn

## gp (__gp) is 0x6000000000010238. The @ltoff entries are at gp - 0x18
## (var), gp - 0x10 (.rodata + 8) and gp - 8 (the descriptor of fn). The
## descriptor of fn has the address of fn and gp.
# HEX:      Contents of section .rodata:
## fn - the start of the segment of .rodata (R_IA64_SEGREL64LSB)
# HEX-NEXT: 4000000000000190 01000000 00000000 10020000 00000000
# HEX:      Contents of section .opd:
# HEX-NEXT: 40000000000001a8 10020000 00000040 38020100 00000060
# HEX:      Contents of section .text:
## movl r2 = 0x123456789abcdef0 (R_IA64_IMM64)
# HEX-NEXT: 40000000000001c0 04000000 01809a78 56341240 0097f766
## addl r3 = 0x10000 (R_IA64_GPREL22), addl r4 = -0x18 (R_IA64_LTOFF22),
## adds r5 = -0x2000 (R_IA64_IMM14)
# HEX-NEXT: 40000000000001d0 0018000a 00244040 f7ff4fa0 0000008c
## addl r6 = -0x10 (R_IA64_LTOFF22 with an addend),
## addl r7 = -8 (R_IA64_LTOFF_FPTR22), addl r8 = 0x1fffff (R_IA64_IMM22)
# HEX-NEXT: 40000000000001e0 0030c0fb ff2770c0 f7ff4f00 f1e7ff97
## br.call to fn: 2 bundles ahead (R_IA64_PCREL21B)
# HEX-NEXT: 40000000000001f0 10000000 01000000 00020000 28000050
## br.call to an undefined weak function: to its own bundle
# HEX-NEXT: 4000000000000200 10000000 01000000 00020000 08000050
# HEX:      Contents of section .got:
# HEX-NEXT: 6000000000010220 38020200 00000060 98010000 00000040
# HEX-NEXT: 6000000000010230 a8010000 00000040
## abs64 (R_IA64_DIR64LSB), abs14 (R_IA64_DIR32LSB), the descriptor of fn
## (R_IA64_FPTR64LSB), var - gp (R_IA64_GPREL64LSB), 0 for fn - the start of
## the data segment (R_IA64_SEGREL64LSB: fn is below the segment, as GNU ld),
## fn - .text (R_IA64_SECREL64LSB), var - gp (R_IA64_GPREL32LSB) and __gp.
# HEX:      Contents of section .data:
# HEX-NEXT: 6000000000020238 f0debc9a 78563412 00e0ffff 00000000
# HEX-NEXT: 6000000000020248 a8010000 00000040 00000100 00000000
# HEX-NEXT: 6000000000020258 00000000 00000000 50000000 00000000
# HEX-NEXT: 6000000000020268 00000100 00000000 38020100 00000060

.text
.global _start
.proc _start
_start:
{ .mlx
  nop.m 0
  movl r2 = abs64#
}
{ .mii
  addl r3 = @gprel(var#), r1
  addl r4 = @ltoff(var#), r1
  adds r5 = abs14#, r0
}
{ .mii
  addl r6 = @ltoff(.rodata + 8), r1
  addl r7 = @ltoff(@fptr(fn#)), r1
  addl r8 = abs22#, r0
}
{ .mib
  nop.m 0
  nop.i 0
  br.call.sptk.many b0 = fn#
}
{ .mib
  nop.m 0
  nop.i 0
  br.call.sptk.many b0 = weakfn#
}
.endp _start
.global fn
.proc fn
fn:
{ .mib
  nop.m 0
  nop.i 0
  br.ret.sptk.many b0
}
.endp fn
.weak weakfn

.rodata
data8 1
data8 @segrel(fn#)
data8 3

.data
var:
data8 abs64#
data4 abs14#
data4 0
data8 @fptr(fn#)
data8 @gprel(var#)
data8 @segrel(fn#)
data8 @secrel(fn#)
data4 @gprel(var#)
data4 0
data8 __gp
