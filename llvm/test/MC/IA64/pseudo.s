# The pseudo-ops of GNU as that have no form of their own in the table:
# chk.s and hint with no unit (the slot selects the unit), mov pr with no
# mask, the inverse parallel compares (andcm, orcm, and.orcm), the FP class
# names of fclass, and br/brl with hints only. The bytes are the bytes that
# GNU as 2.45 writes for the same file.
# RUN: llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj %s -o %t.o 2>&1 \
# RUN:   | count 0
# RUN: llvm-readobj -x .text %t.o | FileCheck %s

        .text
        .explicit
f:
{ .mii
        chk.s r2, f
        hint @pause
        nop.i 0
}
{ .mmi
        chk.s r3, f
        hint 0
        mov pr = r2 ;;
}
{ .mfi
        cmp.ne.andcm p6, p7 = r2, r3
        hint 0
        cmp.lt.orcm p8, p9 = r0, r3
}
{ .mii
        cmp.eq.and.orcm p14, p15 = r2, r3
        tbit.z.andcm p12, p13 = r4, 5
        tnat.nz.orcm p10, p11 = r6 ;;
}
{ .mfi
        nop.m 0
        fclass.m p6, p7 = f2, @nat
        nop.i 0
}
{ .mfi
        nop.m 0
        fclass.nm.unc p14, p15 = f2, @qnan|@snan|@zero
        nop.i 0 ;;
}
{ .mib
        nop.m 0
        nop.i 0
        br.sptk f
}
{ .mib
        nop.m 0
        nop.i 0
        br.dpnt.many.clr b6 ;;
}
{ .mlx
        nop.m 0
        brl.spnt.few f ;;
}

# CHECK:      0x00000000 00000800 40040000 00030000 00000400
# CHECK-NEXT: 0x00000010 09f80ffe 7f060000 000300e0 2f807f0b
# CHECK-NEXT: 0x00000020 0c300806 47300000 00030000 011824d9
# CHECK-NEXT: 0x00000030 01780a06 4e38d054 10182c60 11302851
# CHECK-NEXT: 0x00000040 0c000000 01006010 000f2800 00000400
# CHECK-NEXT: 0x00000050 0d000000 0100f014 c49c2900 00000400
# CHECK-NEXT: 0x00000060 10000000 01000000 00020000 a0ffff48
# CHECK-NEXT: 0x00000070 11000000 01000000 00020000 68008007
# CHECK-NEXT: 0x00000080 05000000 0100ffff ffff7f00 80ffffc9
