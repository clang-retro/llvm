# Control speculation and while loops: ld.s, ldf.s, chk.s and br.wtop. The
# bytes are the bytes that GNU as 2.45 writes for the same file.
# RUN: llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj %s -o %t.o
# RUN: llvm-readobj -x .text %t.o | FileCheck %s

        .text
f:
{ .mmi
        ld1.s r8 = [r9]
        ld2.s r10 = [r11]
        nop.i 0 ;;
}
{ .mmi
        ld4.s r12 = [r13]
        ld8.s r14 = [r15]
        nop.i 0 ;;
}
{ .mmi
        ldfs.s f8 = [r9]
        ldfd.s f9 = [r10]
        nop.i 0 ;;
}
{ .mmi
        ld1.s r8 = [r9], 1
        ld2.s r10 = [r11], -2
        nop.i 0 ;;
}
{ .mmi
        ld4.s r14 = [r15], 4
        ld8.s r16 = [r17], 8
        nop.i 0 ;;
}
{ .mmi
        ldfs.s f9 = [r18], 4
        ldfd.s f10 = [r19], 8
        nop.i 0 ;;
}
{ .mmi
        (p17) chk.s.m r33, g
        nop.m 0
        nop.i 0 ;;
}
{ .mmi
        (p18) chk.s f34, g
        nop.m 0
        nop.i 0 ;;
}
{ .mib
        nop.m 0
        nop.i 0
        (p16) br.wtop.sptk.few f ;;
}
g:
{ .mib
        nop.m 0
        nop.i 0
        br.ret.sptk.many rp ;;
}

# CHECK:      0x00000000 09400012 2010a000 2c502000 00000400
# CHECK-NEXT: 0x00000010 0960001a 3010e000 3c702000 00000400
# CHECK-NEXT: 0x00000020 09400012 30189000 28703000 00000400
# CHECK-NEXT: 0x00000030 09400412 2014a0f0 2f522c00 00000400
# CHECK-NEXT: 0x00000040 0970101e 30140041 44702800 00000400
# CHECK-NEXT: 0x00000050 09481024 301ca040 4c703800 00000400
# CHECK-NEXT: 0x00000060 291a8400 40040000 00020000 00000400
# CHECK-NEXT: 0x00000070 49128800 c0040000 00020000 00000400
# CHECK-NEXT: 0x00000080 11000000 01000000 00020068 80ffff48
# CHECK-NEXT: 0x00000090 11000000 01000000 00020080 08008400
