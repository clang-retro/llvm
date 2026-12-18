! RUN: llvm-mc -triple=shel-unknown-elf -mcpu=sh4al-dsp -show-encoding %s \
! RUN:   | FileCheck %s
! RUN: llvm-mc -triple=sheb-unknown-elf -mcpu=sh4al-dsp -show-encoding %s \
! RUN:   | FileCheck --check-prefix=BE %s

! The instructions that the SH4AL-DSP adds to the SH-DSP: ldrc, the modulo
! controls, the single movx and movy forms (r0 to r3, the .l size, more
! registers), psub Sy,Sx,Dz, the conditional pabs and prnd, pswap, and
! pclr with pmuls. The expected big-endian encodings are the GNU as 2.42
! encodings.

! CHECK: ldrc r3 ! encoding: [0x34,0x43]
! BE:    encoding: [0x43,0x34]
	ldrc r3
! CHECK: ldrc #0 ! encoding: [0x00,0x8a]
! BE:    encoding: [0x8a,0x00]
	ldrc #0
! CHECK: ldrc #255 ! encoding: [0xff,0x8a]
! BE:    encoding: [0x8a,0xff]
	ldrc #255
! CHECK: clrdmxy ! encoding: [0x88,0x00]
! BE:    encoding: [0x00,0x88]
	clrdmxy
! CHECK: setdmx ! encoding: [0x98,0x00]
! BE:    encoding: [0x00,0x98]
	setdmx
! CHECK: setdmy ! encoding: [0xc8,0x00]
! BE:    encoding: [0x00,0xc8]
	setdmy
! CHECK: movx.w @r0,x0 ! encoding: [0x04,0xf1]
! BE:    encoding: [0xf1,0x04]
	movx.w @r0,x0
! CHECK: movx.w @r1+,y0 ! encoding: [0x48,0xf3]
! BE:    encoding: [0xf3,0x48]
	movx.w @r1+,y0
! CHECK: movx.w @r4+r8,y1 ! encoding: [0xcc,0xf0]
! BE:    encoding: [0xf0,0xcc]
	movx.w @r4+r8,y1
! CHECK: movx.w x0,@r0 ! encoding: [0x64,0xf1]
! BE:    encoding: [0xf1,0x64]
	movx.w x0,@r0
! CHECK: movx.w x1,@r1+r8 ! encoding: [0xec,0xf3]
! BE:    encoding: [0xf3,0xec]
	movx.w x1,@r1+r8
! CHECK: movx.l @r0,x1 ! encoding: [0x94,0xf1]
! BE:    encoding: [0xf1,0x94]
	movx.l @r0,x1
! CHECK: movx.l @r5+,y1 ! encoding: [0xd8,0xf2]
! BE:    encoding: [0xf2,0xd8]
	movx.l @r5+,y1
! CHECK: movx.l @r4+r8,x0 ! encoding: [0x1c,0xf0]
! BE:    encoding: [0xf0,0x1c]
	movx.l @r4+r8,x0
! CHECK: movx.l a1,@r1 ! encoding: [0xb4,0xf3]
! BE:    encoding: [0xf3,0xb4]
	movx.l a1,@r1
! CHECK: movx.l x1,@r4+ ! encoding: [0xf8,0xf0]
! BE:    encoding: [0xf0,0xf8]
	movx.l x1,@r4+
! CHECK: movx.l a0,@r5+r8 ! encoding: [0x3c,0xf2]
! BE:    encoding: [0xf2,0x3c]
	movx.l a0,@r5+r8
! CHECK: movy.w @r2,x0 ! encoding: [0x81,0xf2]
! BE:    encoding: [0xf2,0x81]
	movy.w @r2,x0
! CHECK: movy.w @r3+,x1 ! encoding: [0xc2,0xf3]
! BE:    encoding: [0xf3,0xc2]
	movy.w @r3+,x1
! CHECK: movy.w @r6+r9,x1 ! encoding: [0xc3,0xf0]
! BE:    encoding: [0xf0,0xc3]
	movy.w @r6+r9,x1
! CHECK: movy.w y0,@r2 ! encoding: [0x91,0xf2]
! BE:    encoding: [0xf2,0x91]
	movy.w y0,@r2
! CHECK: movy.w y1,@r7+r9 ! encoding: [0xd3,0xf1]
! BE:    encoding: [0xf1,0xd3]
	movy.w y1,@r7+r9
! CHECK: movy.l @r2,y0 ! encoding: [0x21,0xf2]
! BE:    encoding: [0xf2,0x21]
	movy.l @r2,y0
! CHECK: movy.l @r7+,x1 ! encoding: [0xe2,0xf1]
! BE:    encoding: [0xf1,0xe2]
	movy.l @r7+,x1
! CHECK: movy.l @r6+r9,y1 ! encoding: [0x63,0xf0]
! BE:    encoding: [0xf0,0x63]
	movy.l @r6+r9,y1
! CHECK: movy.l a1,@r3 ! encoding: [0x71,0xf3]
! BE:    encoding: [0xf3,0x71]
	movy.l a1,@r3
! CHECK: movy.l y0,@r6+ ! encoding: [0xb2,0xf0]
! BE:    encoding: [0xf0,0xb2]
	movy.l y0,@r6+
! CHECK: movy.l a0,@r7+r9 ! encoding: [0x33,0xf1]
! BE:    encoding: [0xf1,0x33]
	movy.l a0,@r7+r9
! CHECK: movx.l @r0+,x0 ! encoding: [0x18,0xf1]
! BE:    encoding: [0xf1,0x18]
	movx.l @r0+,x0 nopy
! CHECK: movy.l a1,@r2+ ! encoding: [0x72,0xf2]
! BE:    encoding: [0xf2,0x72]
	nopx movy.l a1,@r2+
! CHECK: psub y0,x0,a0 ! encoding: [0x00,0xf8,0x07,0x85]
! BE:    encoding: [0xf8,0x00,0x85,0x07]
	psub y0,x0,a0
! CHECK: psub m1,a1,a1 ! encoding: [0x00,0xf8,0xf5,0x85]
! BE:    encoding: [0xf8,0x00,0x85,0xf5]
	psub m1,a1,a1
! CHECK: dct psub y1,x1,a0 ! encoding: [0x00,0xf8,0x57,0x86]
! BE:    encoding: [0xf8,0x00,0x86,0x57]
	dct psub y1,x1,a0
! CHECK: pabs x0,a0 ! encoding: [0x00,0xf8,0x07,0x88]
! BE:    encoding: [0xf8,0x00,0x88,0x07]
	pabs x0,a0
! CHECK: dct pabs x0,a0 ! encoding: [0x00,0xf8,0x17,0x8a]
! BE:    encoding: [0xf8,0x00,0x8a,0x17]
	dct pabs x0,a0
! CHECK: dcf pabs y1,a1 ! encoding: [0x00,0xf8,0x55,0xab]
! BE:    encoding: [0xf8,0x00,0xab,0x55]
	dcf pabs y1,a1
! CHECK: dct prnd a1,x0 ! encoding: [0x00,0xf8,0xd8,0x9a]
! BE:    encoding: [0xf8,0x00,0x9a,0xd8]
	dct prnd a1,x0
! CHECK: dcf prnd m0,y0 ! encoding: [0x00,0xf8,0x6a,0xbb]
! BE:    encoding: [0xf8,0x00,0xbb,0x6a]
	dcf prnd m0,y0
! CHECK: pswap x0,a0 ! encoding: [0x00,0xf8,0x17,0x9d]
! BE:    encoding: [0xf8,0x00,0x9d,0x17]
	pswap x0,a0
! CHECK: pswap y1,a1g ! encoding: [0x00,0xf8,0x5d,0xbd]
! BE:    encoding: [0xf8,0x00,0xbd,0x5d]
	pswap y1,a1g
! CHECK: dct pswap x1,a0 ! encoding: [0x00,0xf8,0x57,0x9e]
! BE:    encoding: [0xf8,0x00,0x9e,0x57]
	dct pswap x1,a0
! CHECK: pclr a1 pmuls x0,y0,m0 ! encoding: [0x00,0xf8,0x13,0x40]
! BE:    encoding: [0xf8,0x00,0x40,0x13]
	pclr a1 pmuls x0,y0,m0
! CHECK: pclr x0 pmuls a1,a1,a1 ! encoding: [0x00,0xf8,0x1c,0x4f]
! BE:    encoding: [0xf8,0x00,0x4f,0x1c]
	pclr x0 pmuls a1,a1,a1
