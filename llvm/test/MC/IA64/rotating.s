# The instructions of loops with rotating registers: mov ar.ec, mov pr.rot,
# mov pr with a mask, br.ctop and clrrrb. The bytes are the bytes that GNU as
# 2.45 writes for the same file.
# RUN: llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj %s -o %t.o
# RUN: llvm-readobj -x .text %t.o | FileCheck %s

        .text
{ .mii
        nop.m 0
        mov.i ar.ec = r9
        mov pr.rot = 0x10000 ;;
}
{ .mii
        nop.m 0
        mov pr = r9, 0x10000
        nop.i 0 ;;
}
{ .mib
        nop.m 0
        nop.i 0
        br.ctop.sptk.few f ;;
}
f:
{ .mib
        nop.m 0
        nop.i 0
        clrrrb ;;
}

# CHECK:      0x00000000 01000000 01000048 08550020 00000002
# CHECK-NEXT: 0x00000010 01000000 01000048 00800500 00000400
# CHECK-NEXT: 0x00000020 11000000 01000000 000200e0 10000040
# CHECK-NEXT: 0x00000030 11000000 01000000 00020000 00001000
