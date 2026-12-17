# The parser packs the instructions into bundles. A ';;' is a stop, a call
# ends its bundle, and alloc sets the frame of in0, loc0 and out0. The data
# directives of GNU as write the same bytes as there.
# RUN: llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj %s -o %t.o
# RUN: llvm-readobj -x .text -x .data %t.o | FileCheck %s

        .text
        .global f#
        .type   f#, @function
        .proc   f#
f:
        .prologue
        .save   ar.pfs, r34
        alloc   r34 = ar.pfs, 2, 3, 2, 0
        .body
        mov     loc1 = rp
        add     out0 = in0, in1
        mov     out1 = 7
        ;;
        br.call.sptk.many rp = g#
        cmp.eq  p6, p7 = 0, r8
        ;;
(p6)    mov     r8 = loc2
(p7)    adds    r8 = 1, r8
        mov     rp = loc1
        mov.i   ar.pfs = r34
        ;;
        br.ret.sptk.many rp
        .endp   f#
        .size   f#, . - f#

        .data
        .align  8
        data1   1, 2
        data2   0x1234
        data4.ua 0x12345678
        data8   0x1122334455667788
        real4   1.5
        real8   -2.25
        string  "ab"
        stringz "c"

# CHECK: Hex dump of section '.text':
# CHECK-NEXT: 0x00000000 00101d0a 80053002 006200a0 040a0180
# CHECK-NEXT: 0x00000010 01301d00 00240000 00020000 00000400
# CHECK-NEXT: 0x00000020 10000000 01000000 00020000 08000050
# CHECK-NEXT: 0x00000030 0a300010 07b98100 9000c203 11400084
# CHECK-NEXT: 0x00000040 01000000 01000018 05800300 2002aa00
# CHECK-NEXT: 0x00000050 11000000 01000000 00020080 08008400
# CHECK: Hex dump of section '.data':
# CHECK-NEXT: 0x00000000 01023412 78563412 88776655 44332211
# CHECK-NEXT: 0x00000010 0000c03f 00000000 00000000 000002c0
# CHECK-NEXT: 0x00000020 61626300
