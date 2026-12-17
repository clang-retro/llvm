# REQUIRES: ia64
## The unwind tables of all the text sections go in one .IA_64.unwind, in the
## order of the code, and PT_IA_64_UNWIND covers it. The unwind table and the
## code are in one segment, so that the @segrel values of the table are
## offsets in the segment of the code.
# RUN: llvm-mc -filetype=obj -triple=ia64-unknown-linux-gnu %s -o %t.o
# RUN: ld.lld %t.o -o %t
# RUN: llvm-readelf -S -l %t | FileCheck %s
# RUN: llvm-objdump -s -j .IA_64.unwind %t | FileCheck --check-prefix=HEX %s

# CHECK:      .IA_64.unwind      IA_64_UNWIND 4000000000000120 {{.*}} 000030 00 AL 3 3 8
# CHECK-NEXT: .IA_64.unwind_info PROGBITS     4000000000000150 {{.*}} 000020 00 A  0 0 8
# CHECK-NEXT: .text              PROGBITS     4000000000000170 {{.*}} 000020 00 AX 0 0 16

# CHECK:      LOAD         0x000000 0x4000000000000000 {{.*}} R E 0x10000
# CHECK:      IA_64_UNWIND 0x000120 0x4000000000000120 0x4000000000000120 0x000030 0x000030 R 0x8
# CHECK:      Section to Segment mapping:
# CHECK-NEXT:   Segment Sections...
# CHECK-NEXT:    00
# CHECK-NEXT:    01 .IA_64.unwind .IA_64.unwind_info .text {{$}}
# CHECK-NEXT:    02 {{$}}
# CHECK-NEXT:    03 .IA_64.unwind {{$}}

## Each entry is the start and the end of a procedure and its unwind
## information, relative to the start of the segment.
# HEX:      4000000000000120 70010000 00000000 80010000 00000000
# HEX-NEXT: 4000000000000130 50010000 00000000 80010000 00000000
# HEX-NEXT: 4000000000000140 90010000 00000000 60010000 00000000

.text
.global _start
.proc _start
_start:
  .prologue
  .save ar.pfs, r32
  alloc r32 = ar.pfs, 0, 1, 0, 0
  .body
  br.ret.sptk.many b0
.endp _start

.section .text.f,"ax",@progbits
.global f
.proc f
f:
  .prologue
  .save rp, r33
  mov r33 = b0
  .body
  br.ret.sptk.many b0
.endp f
