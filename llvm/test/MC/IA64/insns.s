# Each bundle holds one instruction of each instruction format. The bytes are
# the bytes that GNU as 2.45 writes for the same file.
# RUN: llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj %s -o %t.o
# RUN: llvm-readobj -x .text %t.o | FileCheck %s

        .text
        .explicit
L0:
{ .mmi
        add r100 = r77, r120
        nop.m 0
        nop.i 0
}

{ .mmi
        add r33 = r2, r4, 1
        nop.m 0
        nop.i 0
}

{ .mmi
        sub r100 = r77, r120
        nop.m 0
        nop.i 0
}

{ .mmi
        sub r33 = r2, r4, 1
        nop.m 0
        nop.i 0
}

{ .mmi
        addp4 r100 = r77, r120
        nop.m 0
        nop.i 0
}

{ .mmi
        and r100 = r77, r120
        nop.m 0
        nop.i 0
}

{ .mmi
        andcm r100 = r77, r120
        nop.m 0
        nop.i 0
}

{ .mmi
        or r100 = r77, r120
        nop.m 0
        nop.i 0
}

{ .mmi
        xor r100 = r77, r120
        nop.m 0
        nop.i 0
}

{ .mmi
        shladd r100 = r77, 2, r120
        nop.m 0
        nop.i 0
}

{ .mmi
        sub r5 = -128, r17
        nop.m 0
        nop.i 0
}

{ .mmi
        and r33 = 5, r4
        nop.m 0
        nop.i 0
}

{ .mmi
        andcm r33 = 5, r4
        nop.m 0
        nop.i 0
}

{ .mmi
        or r33 = 5, r4
        nop.m 0
        nop.i 0
}

{ .mmi
        xor r33 = 5, r4
        nop.m 0
        nop.i 0
}

{ .mmi
        adds r100 = 8191, r120
        nop.m 0
        nop.i 0
}

{ .mmi
        addp4 r33 = 100, r4
        nop.m 0
        nop.i 0
}

{ .mmi
        addl r100 = 2097151, r2
        nop.m 0
        nop.i 0
}

{ .mmi
        mov r100 = r120
        nop.m 0
        nop.i 0
}

{ .mmi
        mov r33 = 1000
        nop.m 0
        nop.i 0
}

{ .mmi
        add r5 = -8192, r17
        nop.m 0
        nop.i 0
}

{ .mmi
        cmp.eq p63, p40 = r77, r120
        nop.m 0
        nop.i 0
}

{ .mmi
        cmp.gt p63, p40 = r120, r77
        nop.m 0
        nop.i 0
}

{ .mmi
        cmp.ltu p63, p40 = r77, r120
        nop.m 0
        nop.i 0
}

{ .mmi
        cmp.eq p1, p2 = 5, r4
        nop.m 0
        nop.i 0
}

{ .mmi
        cmp.ltu p1, p2 = 5, r4
        nop.m 0
        nop.i 0
}

{ .mmi
        cmp.gt p2, p1 = 5, r4
        nop.m 0
        nop.i 0
}

{ .mmi
        cmp.lt.unc p63, p40 = r77, r120
        nop.m 0
        nop.i 0
}

{ .mmi
        cmp.lt.unc p1, p2 = 5, r4
        nop.m 0
        nop.i 0
}

{ .mmi
        cmp4.ne.or p63, p40 = r77, r120
        nop.m 0
        nop.i 0
}

{ .mmi
        cmp4.ne.or p1, p2 = 5, r4
        nop.m 0
        nop.i 0
}

{ .mii
        nop.m 0
        shl r100 = r77, r120
        nop.i 0
}

{ .mii
        nop.m 0
        shr r100 = r120, r77
        nop.i 0
}

{ .mii
        nop.m 0
        shr.u r100 = r120, r77
        nop.i 0
}

{ .mii
        nop.m 0
        shl r33 = r2, 17
        nop.i 0
}

{ .mii
        nop.m 0
        shr r33 = r4, 17
        nop.i 0
}

{ .mii
        nop.m 0
        shr.u r33 = r4, 17
        nop.i 0
}

{ .mii
        nop.m 0
        shrp r100 = r77, r120, 1
        nop.i 0
}

{ .mii
        nop.m 0
        extr r100 = r120, 5, 1
        nop.i 0
}

{ .mii
        nop.m 0
        extr.u r100 = r120, 5, 1
        nop.i 0
}

{ .mii
        nop.m 0
        dep.z r100 = r77, 5, 1
        nop.i 0
}

{ .mii
        nop.m 0
        dep.z r33 = 5, 17, 8
        nop.i 0
}

{ .mii
        nop.m 0
        dep r100 = -1, r120, 5, 1
        nop.i 0
}

{ .mii
        nop.m 0
        dep r33 = r2, r4, 17, 8
        nop.i 0
}

{ .mii
        nop.m 0
        zxt4 r100 = r120
        nop.i 0
}

{ .mii
        nop.m 0
        sxt1 r100 = r120
        nop.i 0
}

{ .mii
        nop.m 0
        czx1.l r100 = r120
        nop.i 0
}

{ .mii
        nop.m 0
        popcnt r100 = r120
        nop.i 0
}

{ .mii
        nop.m 0
        mix4.r r100 = r77, r120
        nop.i 0
}

{ .mii
        nop.m 0
        mov b6 = r9
        nop.i 0
}

{ .mii
        nop.m 0
        mov.i ar.lc = r77
        nop.i 0
}

{ .mii
        nop.m 0
        mov.i ar.ec = 5
        nop.i 0
}

{ .mii
        nop.m 0
        mov.i r5 = ar.pfs
        nop.i 0
}

{ .mii
        nop.m 0
        nop.i 0x100000
        nop.i 0
}

{ .mii
        nop.m 0
        break.i 0x100000
        nop.i 0
}

{ .mii
        nop.m 0
        tbit.z p63, p40 = r120, 5
        nop.i 0
}

{ .mii
        nop.m 0
        tbit.nz.unc p40, p63 = r120, 5
        nop.i 0
}

{ .mii
        nop.m 0
        tnat.z p63, p40 = r120
        nop.i 0
}

{ .mmi
        ld1.s r100 = [r120]
        nop.m 0
        nop.i 0
}

{ .mmi
        ld1.s r33 = [r4], r2
        nop.m 0
        nop.i 0
}

{ .mmi
        ld1.s r5 = [r17], -256
        nop.m 0
        nop.i 0
}

{ .mmi
        ld4.acq r100 = [r120]
        nop.m 0
        nop.i 0
}

{ .mmi
        ld4.acq r33 = [r4], r2
        nop.m 0
        nop.i 0
}

{ .mmi
        ld4.acq r5 = [r17], -256
        nop.m 0
        nop.i 0
}

{ .mmi
        st4.rel [r120] = r77
        nop.m 0
        nop.i 0
}

{ .mmi
        st4.rel [r4] = r2, 8
        nop.m 0
        nop.i 0
}

{ .mmi
        xchg4 r100 = [r120], r77
        nop.m 0
        nop.i 0
}

{ .mmi
        ld8 r100 = [r120]
        nop.m 0
        nop.i 0
}

{ .mmi
        ld8 r33 = [r4], r2
        nop.m 0
        nop.i 0
}

{ .mmi
        ld8 r5 = [r17], -256
        nop.m 0
        nop.i 0
}

{ .mmi
        st8 [r120] = r77
        nop.m 0
        nop.i 0
}

{ .mmi
        st8 [r4] = r2, 8
        nop.m 0
        nop.i 0
}

{ .mmi
        cmpxchg8.acq r100 = [r120], r77, ar.ccv
        nop.m 0
        nop.i 0
}

{ .mmi
        ld8.fill r100 = [r120]
        nop.m 0
        nop.i 0
}

{ .mmi
        ld8.fill r33 = [r4], r2
        nop.m 0
        nop.i 0
}

{ .mmi
        ld8.fill r5 = [r17], -256
        nop.m 0
        nop.i 0
}

{ .mmi
        st8.spill [r120] = r77
        nop.m 0
        nop.i 0
}

{ .mmi
        st8.spill [r4] = r2, 8
        nop.m 0
        nop.i 0
}

{ .mmi
        fetchadd8.acq r100 = [r120], -1
        nop.m 0
        nop.i 0
}

{ .mmi
        stfs [r120] = f77
        nop.m 0
        nop.i 0
}

{ .mmi
        stfs [r4] = f2, 8
        nop.m 0
        nop.i 0
}

{ .mmi
        ldfd f100 = [r120]
        nop.m 0
        nop.i 0
}

{ .mmi
        ldfd f33 = [r4], r2
        nop.m 0
        nop.i 0
}

{ .mmi
        ldfd f6 = [r17], -256
        nop.m 0
        nop.i 0
}

{ .mmi
        ldfe f100 = [r120]
        nop.m 0
        nop.i 0
}

{ .mmi
        ldfe f33 = [r4], r2
        nop.m 0
        nop.i 0
}

{ .mmi
        ldfe f6 = [r17], -256
        nop.m 0
        nop.i 0
}

{ .mmi
        stf.spill [r120] = f77
        nop.m 0
        nop.i 0
}

{ .mmi
        stf.spill [r4] = f2, 8
        nop.m 0
        nop.i 0
}

{ .mmi
        lfetch.nt1 [r120]
        nop.m 0
        nop.i 0
}

{ .mmi
        lfetch.nt1 [r4], r2
        nop.m 0
        nop.i 0
}

{ .mmi
        lfetch.nt1 [r17], -256
        nop.m 0
        nop.i 0
}

{ .mmi
        setf.sig f100 = r77
        nop.m 0
        nop.i 0
}

{ .mmi
        getf.d r100 = f77
        nop.m 0
        nop.i 0
}

{ .mmi
        mov.m ar.unat = r77
        nop.m 0
        nop.i 0
}

{ .mmi
        mov.m ar.rsc = 5
        nop.m 0
        nop.i 0
}

{ .mmi
        mov.m r5 = ar.ccv
        nop.m 0
        nop.i 0
}

{ .mmi
        sum 0x7fffff
        nop.m 0
        nop.i 0
}

{ .mmi
        invala
        nop.m 0
        nop.i 0
}

{ .mmi
        mf
        nop.m 0
        nop.i 0
}

{ .mmi
        srlz.i
        nop.m 0
        nop.i 0
}

{ .mmi
        flushrs
        nop.m 0
        nop.i 0
}

{ .mmi
        loadrs
        nop.m 0
        nop.i 0
}

{ .mmi
        fc r120
        nop.m 0
        nop.i 0
}

{ .mmi
        nop.m 0x100000
        nop.m 0
        nop.i 0
}

{ .mmi
        break.m 0x100000
        nop.m 0
        nop.i 0
}

{ .mfi
        nop.m 0
        fma.d.s1 f100 = f120, f99, f77
        nop.i 0
}

{ .mfi
        nop.m 0
        fms f100 = f120, f99, f77
        nop.i 0
}

{ .mfi
        nop.m 0
        fnma.s f100 = f120, f99, f77
        nop.i 0
}

{ .mfi
        nop.m 0
        fpma f100 = f120, f99, f77
        nop.i 0
}

{ .mfi
        nop.m 0
        fadd f100 = f120, f77
        nop.i 0
}

{ .mfi
        nop.m 0
        fmpy f100 = f120, f99
        nop.i 0
}

{ .mfi
        nop.m 0
        fnorm.s f100 = f120
        nop.i 0
}

{ .mfi
        nop.m 0
        fsub.d f100 = f120, f77
        nop.i 0
}

{ .mfi
        nop.m 0
        fcvt.xuf f100 = f120
        nop.i 0
}

{ .mfi
        nop.m 0
        xma.l f100 = f120, f99, f77
        nop.i 0
}

{ .mfi
        nop.m 0
        xma.hu f100 = f120, f99, f77
        nop.i 0
}

{ .mfi
        nop.m 0
        fselect f100 = f120, f99, f77
        nop.i 0
}

{ .mfi
        nop.m 0
        fcmp.eq p63, p40 = f77, f120
        nop.i 0
}

{ .mfi
        nop.m 0
        fcmp.ge.unc p63, p40 = f120, f77
        nop.i 0
}

{ .mfi
        nop.m 0
        fmin f100 = f77, f120
        nop.i 0
}

{ .mfi
        nop.m 0
        fcvt.fx.trunc f100 = f77
        nop.i 0
}

{ .mfi
        nop.m 0
        fclrf
        nop.i 0
}

{ .mfi
        nop.m 0
        frcpa.s0 f100, p40 = f77, f120
        nop.i 0
}

{ .mfi
        nop.m 0
        fsetc.s0 0x7f, 0x7f
        nop.i 0
}

{ .mfi
        nop.m 0
        frsqrta.s1 f100, p40 = f120
        nop.i 0
}

{ .mfi
        nop.m 0
        fclass.m p63, p40 = f77, 0x100
        nop.i 0
}

{ .mfi
        nop.m 0
        fmerge.s f100 = f77, f120
        nop.i 0
}

{ .mfi
        nop.m 0
        fmerge.se f100 = f77, f120
        nop.i 0
}

{ .mfi
        nop.m 0
        fand f100 = f77, f120
        nop.i 0
}

{ .mfi
        nop.m 0
        fabs f100 = f120
        nop.i 0
}

{ .mfi
        nop.m 0
        fneg f100 = f90
        nop.i 0
}

{ .mfi
        nop.m 0
        fcvt.xf f100 = f77
        nop.i 0
}

{ .mfi
        nop.m 0
        nop.f 0x100000
        nop.i 0
}

{ .mib
        nop.m 0
        nop.i 0
        br.ia.sptk b2
}

{ .mib
        nop.m 0
        nop.i 0
        br.cond.sptk.few L0
}

{ .mib
        nop.m 0
        nop.i 0
        br.cloop.sptk.few L0
}

{ .mib
        nop.m 0
        nop.i 0
        br.cond.sptk.few b5
}

{ .mib
        nop.m 0
        nop.i 0
        br.call.sptk.many b1 = L0
}

{ .mib
        nop.m 0
        nop.i 0
        br.ret.sptk.many b2
}

{ .mib
        nop.m 0
        nop.i 0
        br.call.sptk.many b7 = b5
}

{ .mlx
        nop.m 0
        brl.cond.sptk.many L0
}

{ .mlx
        nop.m 0
        brl.call.sptk.many b1 = L0
}

{ .mib
        nop.m 0
        nop.i 0
        cover
}

{ .mib
        nop.m 0
        nop.i 0
        nop.b 0x100000
}

{ .mib
        nop.m 0
        nop.i 0
        break.b 0x100000
}

{ .mlx
        nop.m 0
        movl r100 = -5
}

# CHECK: 0x00000000 082037f1 00200000 00020000 00000400
# CHECK-NEXT: 0x00000010 08080908 01200000 00020000 00000400
# CHECK-NEXT: 0x00000020 082037f1 05200000 00020000 00000400
# CHECK-NEXT: 0x00000030 08080908 04200000 00020000 00000400
# CHECK-NEXT: 0x00000040 082037f1 08200000 00020000 00000400
# CHECK-NEXT: 0x00000050 082037f1 0c200000 00020000 00000400
# CHECK-NEXT: 0x00000060 082037f1 0d200000 00020000 00000400
# CHECK-NEXT: 0x00000070 082037f1 0e200000 00020000 00000400
# CHECK-NEXT: 0x00000080 082037f1 0f200000 00020000 00000400
# CHECK-NEXT: 0x00000090 082037f1 11200000 00020000 00000400
# CHECK-NEXT: 0x000000a0 08280022 25220000 00020000 00000400
# CHECK-NEXT: 0x000000b0 08081508 2c200000 00020000 00000400
# CHECK-NEXT: 0x000000c0 08081508 2d200000 00020000 00000400
# CHECK-NEXT: 0x000000d0 08081508 2e200000 00020000 00000400
# CHECK-NEXT: 0x000000e0 08081508 2f200000 00020000 00000400
# CHECK-NEXT: 0x000000f0 0820fff1 3f210000 00020000 00000400
# CHECK-NEXT: 0x00000100 08089109 80210000 00020000 00000400
# CHECK-NEXT: 0x00000110 0820fffd ff250000 00020000 00000400
# CHECK-NEXT: 0x00000120 082003f0 00210000 00020000 00000400
# CHECK-NEXT: 0x00000130 0808a101 07240000 00020000 00000400
# CHECK-NEXT: 0x00000140 08280022 00230000 00020000 00000400
# CHECK-NEXT: 0x00000150 08f835f1 28380000 00020000 00000400
# CHECK-NEXT: 0x00000160 08f835f1 28300000 00020000 00000400
# CHECK-NEXT: 0x00000170 08f835f1 28340000 00020000 00000400
# CHECK-NEXT: 0x00000180 08081408 02390000 00020000 00000400
# CHECK-NEXT: 0x00000190 08081408 02350000 00020000 00000400
# CHECK-NEXT: 0x000001a0 08081008 02310000 00020000 00000400
# CHECK-NEXT: 0x000001b0 08f837f1 28300000 00020000 00000400
# CHECK-NEXT: 0x000001c0 08081608 02310000 00020000 00000400
# CHECK-NEXT: 0x000001d0 08f837f1 e8340000 00020000 00000400
# CHECK-NEXT: 0x000001e0 08081608 c2350000 00020000 00000400
# CHECK-NEXT: 0x000001f0 00000000 0100406e e2913c00 00000400
# CHECK-NEXT: 0x00000200 00000000 0100406e e2893c00 00000400
# CHECK-NEXT: 0x00000210 00000000 0100406e e2813c00 00000400
# CHECK-NEXT: 0x00000220 00000000 01001012 b8dc2900 00000400
# CHECK-NEXT: 0x00000230 00000000 0100101a 115c2900 00000400
# CHECK-NEXT: 0x00000240 00000000 01001012 115c2900 00000400
# CHECK-NEXT: 0x00000250 00000000 0100406e e2032b00 00000400
# CHECK-NEXT: 0x00000260 00000000 0100405e e0012900 00000400
# CHECK-NEXT: 0x00000270 00000000 01004056 e0012900 00000400
# CHECK-NEXT: 0x00000280 00000000 0100406e ea802900 00000400
# CHECK-NEXT: 0x00000290 00000000 0100102a b88f2900 00000400
# CHECK-NEXT: 0x000002a0 00000000 010040a6 e3812f00 00000400
# CHECK-NEXT: 0x000002b0 00000000 01001012 10ce2500 00000400
# CHECK-NEXT: 0x000002c0 00000000 01004006 e0250000 00000400
# CHECK-NEXT: 0x000002d0 00000000 01004006 e0290000 00000400
# CHECK-NEXT: 0x000002e0 00000000 01004006 e0310000 00000400
# CHECK-NEXT: 0x000002f0 00000000 01004006 e0a53900 00000400
# CHECK-NEXT: 0x00000300 00000000 0100406e e2213e00 00000400
# CHECK-NEXT: 0x00000310 00000000 01006048 04800300 00000400
# CHECK-NEXT: 0x00000320 00000000 01000068 06550000 00000400
# CHECK-NEXT: 0x00000330 00000000 01000028 08150000 00000400
# CHECK-NEXT: 0x00000340 00000000 01005000 00650000 00000400
# CHECK-NEXT: 0x00000350 00000000 01000000 00020400 00000400
# CHECK-NEXT: 0x00000360 00000000 01000000 00000400 00000400
# CHECK-NEXT: 0x00000370 00000000 0100f053 e0512800 00000400
# CHECK-NEXT: 0x00000380 00000000 0100f057 e0512800 00000400
# CHECK-NEXT: 0x00000390 00000000 0100f00b e0512800 00000400
# CHECK-NEXT: 0x000003a0 082003f0 20100000 00020000 00000400
# CHECK-NEXT: 0x000003b0 08080908 20120000 00020000 00000400
# CHECK-NEXT: 0x000003c0 08280022 20160000 00020000 00000400
# CHECK-NEXT: 0x000003d0 082003f0 b0100000 00020000 00000400
# CHECK-NEXT: 0x000003e0 08080908 b0120000 00020000 00000400
# CHECK-NEXT: 0x000003f0 08280022 b0160000 00020000 00000400
# CHECK-NEXT: 0x00000400 080034f1 b0110000 00020000 00000400
# CHECK-NEXT: 0x00000410 08400808 b0150000 00020000 00000400
# CHECK-NEXT: 0x00000420 082037f1 51100000 00020000 00000400
# CHECK-NEXT: 0x00000430 082003f0 18100000 00020000 00000400
# CHECK-NEXT: 0x00000440 08080908 18120000 00020000 00000400
# CHECK-NEXT: 0x00000450 08280022 18160000 00020000 00000400
# CHECK-NEXT: 0x00000460 080034f1 98110000 00020000 00000400
# CHECK-NEXT: 0x00000470 08400808 98150000 00020000 00000400
# CHECK-NEXT: 0x00000480 082037f1 19100000 00020000 00000400
# CHECK-NEXT: 0x00000490 082003f0 d8100000 00020000 00000400
# CHECK-NEXT: 0x000004a0 08080908 d8120000 00020000 00000400
# CHECK-NEXT: 0x000004b0 08280022 d8160000 00020000 00000400
# CHECK-NEXT: 0x000004c0 080034f1 d8110000 00020000 00000400
# CHECK-NEXT: 0x000004d0 08400808 d8150000 00020000 00000400
# CHECK-NEXT: 0x000004e0 08201ff0 99100000 00020000 00000400
# CHECK-NEXT: 0x000004f0 080034f1 90190000 00020000 00000400
# CHECK-NEXT: 0x00000500 08400808 901d0000 00020000 00000400
# CHECK-NEXT: 0x00000510 082003f0 18180000 00020000 00000400
# CHECK-NEXT: 0x00000520 08080908 181a0000 00020000 00000400
# CHECK-NEXT: 0x00000530 08300022 181e0000 00020000 00000400
# CHECK-NEXT: 0x00000540 082003f0 00180000 00020000 00000400
# CHECK-NEXT: 0x00000550 08080908 001a0000 00020000 00000400
# CHECK-NEXT: 0x00000560 08300022 001e0000 00020000 00000400
# CHECK-NEXT: 0x00000570 080034f1 d8190000 00020000 00000400
# CHECK-NEXT: 0x00000580 08400808 d81d0000 00020000 00000400
# CHECK-NEXT: 0x00000590 080000f0 62190000 00020000 00000400
# CHECK-NEXT: 0x000005a0 08000808 621b0000 00020000 00000400
# CHECK-NEXT: 0x000005b0 08000022 621f0000 00020000 00000400
# CHECK-NEXT: 0x000005c0 08203701 e1180000 00020000 00000400
# CHECK-NEXT: 0x000005d0 08203701 f9100000 00020000 00000400
# CHECK-NEXT: 0x000005e0 08003449 2a040000 00020000 00000400
# CHECK-NEXT: 0x000005f0 08001420 28000000 00020000 00000400
# CHECK-NEXT: 0x00000600 08280040 22040000 00020000 00000400
# CHECK-NEXT: 0x00000610 08f8ffff 34000000 00020000 00000400
# CHECK-NEXT: 0x00000620 08000000 10000000 00020000 00000400
# CHECK-NEXT: 0x00000630 08000000 22000000 00020000 00000400
# CHECK-NEXT: 0x00000640 09000000 31000000 00020000 00000400
# CHECK-NEXT: 0x00000650 09000000 0c000000 00020000 00000400
# CHECK-NEXT: 0x00000660 08000000 0a000000 00020000 00000400
# CHECK-NEXT: 0x00000670 080000f0 30040000 00020000 00000400
# CHECK-NEXT: 0x00000680 08000000 01020000 00020000 00000400
# CHECK-NEXT: 0x00000690 08000000 00020000 00020000 00000400
# CHECK-NEXT: 0x000006a0 0c000000 0100406e e2c74900 00000400
# CHECK-NEXT: 0x000006b0 0c000000 0100406e e2c75000 00000400
# CHECK-NEXT: 0x000006c0 0c000000 0100406e e2c76400 00000400
# CHECK-NEXT: 0x000006d0 0c000000 0100406e e2c74c00 00000400
# CHECK-NEXT: 0x000006e0 0c000000 0100406e e2034000 00000400
# CHECK-NEXT: 0x000006f0 0c000000 01004006 e0c74000 00000400
# CHECK-NEXT: 0x00000700 0c000000 01004006 e0034400 00000400
# CHECK-NEXT: 0x00000710 0c000000 0100406e e2035800 00000400
# CHECK-NEXT: 0x00000720 0c000000 01004006 e0034000 00000400
# CHECK-NEXT: 0x00000730 0c000000 0100406e e2c77400 00000400
# CHECK-NEXT: 0x00000740 0c000000 0100406e e2c77600 00000400
# CHECK-NEXT: 0x00000750 0c000000 0100406e e2c77000 00000400
# CHECK-NEXT: 0x00000760 0c000000 0100f06b e2512000 00000400
# CHECK-NEXT: 0x00000770 0c000000 0100f06f e2d12000 00000400
# CHECK-NEXT: 0x00000780 0c000000 0100406e e2290000 00000400
# CHECK-NEXT: 0x00000790 0c000000 0100406e 02340000 00000400
# CHECK-NEXT: 0x000007a0 0c000000 01000000 000a0000 00000400
# CHECK-NEXT: 0x000007b0 0c000000 0100406e e2d10000 00000400
# CHECK-NEXT: 0x000007c0 0c000000 010000f8 ff090000 00000400
# CHECK-NEXT: 0x000007d0 0c000000 01004006 e0d10500 00000400
# CHECK-NEXT: 0x000007e0 0c000000 0100f06b 02512800 00000400
# CHECK-NEXT: 0x000007f0 0c000000 0100406e e2210000 00000400
# CHECK-NEXT: 0x00000800 0c000000 0100406e e2250000 00000400
# CHECK-NEXT: 0x00000810 0c000000 0100406e e2590000 00000400
# CHECK-NEXT: 0x00000820 0c000000 01004006 e0210000 00000400
# CHECK-NEXT: 0x00000830 0c000000 010040d6 6a230000 00000400
# CHECK-NEXT: 0x00000840 0c000000 0100406e 02380000 00000400
# CHECK-NEXT: 0x00000850 0c000000 01000000 00020400 00000400
# CHECK-NEXT: 0x00000860 10000000 01000000 00020020 20008000
# CHECK-NEXT: 0x00000870 10000000 01000000 00020000 90f7ff48
# CHECK-NEXT: 0x00000880 10000000 01000000 000200a0 80f7ff48
# CHECK-NEXT: 0x00000890 10000000 01000000 00020000 50008000
# CHECK-NEXT: 0x000008a0 10000000 01000000 00020020 68f7ff58
# CHECK-NEXT: 0x000008b0 10000000 01000000 00020080 28008400
# CHECK-NEXT: 0x000008c0 10000000 01000000 000200e0 58008010
# CHECK-NEXT: 0x000008d0 04000000 0100ffff ffff7f00 38f7ffc8
# CHECK-NEXT: 0x000008e0 04000000 0100ffff ffff7f20 28f7ffd8
# CHECK-NEXT: 0x000008f0 11000000 01000000 00020000 00000800
# CHECK-NEXT: 0x00000900 10000000 01000000 00020000 00000028
# CHECK-NEXT: 0x00000910 10000000 01000000 00020000 00000008
# CHECK-NEXT: 0x00000920 05000000 01c0ffff ffff7f80 bcf7ff6f
