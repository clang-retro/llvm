! RUN: llvm-mc -triple=sh4el-unknown-elf -mcpu=sh4a -show-encoding %s \
! RUN:   | FileCheck %s
! RUN: llvm-mc -triple=sh4eb-unknown-elf -mcpu=sh4a -show-encoding %s \
! RUN:   | FileCheck --check-prefix=BE %s

! Each form of the SH-4A instruction set, with the first, a middle and the
! last operand values of its encoding. The expected encodings are the
! GNU as 2.42 encodings.

! CHECK: stc sr,r0 ! encoding: [0x02,0x00]
! BE:    encoding: [0x00,0x02]
	stc	sr,r0
! CHECK: stc sr,r8 ! encoding: [0x02,0x08]
! BE:    encoding: [0x08,0x02]
	stc	sr,r8
! CHECK: stc sr,r15 ! encoding: [0x02,0x0f]
! BE:    encoding: [0x0f,0x02]
	stc	sr,r15
! CHECK: bsrf r0 ! encoding: [0x03,0x00]
! BE:    encoding: [0x00,0x03]
	bsrf	r0
! CHECK: bsrf r8 ! encoding: [0x03,0x08]
! BE:    encoding: [0x08,0x03]
	bsrf	r8
! CHECK: bsrf r15 ! encoding: [0x03,0x0f]
! BE:    encoding: [0x0f,0x03]
	bsrf	r15
! CHECK: mov.b r0,@(r0,r0) ! encoding: [0x04,0x00]
! BE:    encoding: [0x00,0x04]
	mov.b	r0,@(r0,r0)
! CHECK: mov.b r0,@(r0,r8) ! encoding: [0x04,0x08]
! BE:    encoding: [0x08,0x04]
	mov.b	r0,@(r0,r8)
! CHECK: mov.b r15,@(r0,r15) ! encoding: [0xf4,0x0f]
! BE:    encoding: [0x0f,0xf4]
	mov.b	r15,@(r0,r15)
! CHECK: mov.w r0,@(r0,r0) ! encoding: [0x05,0x00]
! BE:    encoding: [0x00,0x05]
	mov.w	r0,@(r0,r0)
! CHECK: mov.w r0,@(r0,r8) ! encoding: [0x05,0x08]
! BE:    encoding: [0x08,0x05]
	mov.w	r0,@(r0,r8)
! CHECK: mov.w r15,@(r0,r15) ! encoding: [0xf5,0x0f]
! BE:    encoding: [0x0f,0xf5]
	mov.w	r15,@(r0,r15)
! CHECK: mov.l r0,@(r0,r0) ! encoding: [0x06,0x00]
! BE:    encoding: [0x00,0x06]
	mov.l	r0,@(r0,r0)
! CHECK: mov.l r0,@(r0,r8) ! encoding: [0x06,0x08]
! BE:    encoding: [0x08,0x06]
	mov.l	r0,@(r0,r8)
! CHECK: mov.l r15,@(r0,r15) ! encoding: [0xf6,0x0f]
! BE:    encoding: [0x0f,0xf6]
	mov.l	r15,@(r0,r15)
! CHECK: mul.l r0,r0 ! encoding: [0x07,0x00]
! BE:    encoding: [0x00,0x07]
	mul.l	r0,r0
! CHECK: mul.l r0,r8 ! encoding: [0x07,0x08]
! BE:    encoding: [0x08,0x07]
	mul.l	r0,r8
! CHECK: mul.l r15,r15 ! encoding: [0xf7,0x0f]
! BE:    encoding: [0x0f,0xf7]
	mul.l	r15,r15
! CHECK: clrt ! encoding: [0x08,0x00]
! BE:    encoding: [0x00,0x08]
	clrt
! CHECK: nop ! encoding: [0x09,0x00]
! BE:    encoding: [0x00,0x09]
	nop
! CHECK: sts mach,r0 ! encoding: [0x0a,0x00]
! BE:    encoding: [0x00,0x0a]
	sts	mach,r0
! CHECK: sts mach,r8 ! encoding: [0x0a,0x08]
! BE:    encoding: [0x08,0x0a]
	sts	mach,r8
! CHECK: sts mach,r15 ! encoding: [0x0a,0x0f]
! BE:    encoding: [0x0f,0x0a]
	sts	mach,r15
! CHECK: rts ! encoding: [0x0b,0x00]
! BE:    encoding: [0x00,0x0b]
	rts
! CHECK: mov.b @(r0,r0),r0 ! encoding: [0x0c,0x00]
! BE:    encoding: [0x00,0x0c]
	mov.b	@(r0,r0),r0
! CHECK: mov.b @(r0,r0),r8 ! encoding: [0x0c,0x08]
! BE:    encoding: [0x08,0x0c]
	mov.b	@(r0,r0),r8
! CHECK: mov.b @(r0,r15),r15 ! encoding: [0xfc,0x0f]
! BE:    encoding: [0x0f,0xfc]
	mov.b	@(r0,r15),r15
! CHECK: mov.w @(r0,r0),r0 ! encoding: [0x0d,0x00]
! BE:    encoding: [0x00,0x0d]
	mov.w	@(r0,r0),r0
! CHECK: mov.w @(r0,r0),r8 ! encoding: [0x0d,0x08]
! BE:    encoding: [0x08,0x0d]
	mov.w	@(r0,r0),r8
! CHECK: mov.w @(r0,r15),r15 ! encoding: [0xfd,0x0f]
! BE:    encoding: [0x0f,0xfd]
	mov.w	@(r0,r15),r15
! CHECK: mov.l @(r0,r0),r0 ! encoding: [0x0e,0x00]
! BE:    encoding: [0x00,0x0e]
	mov.l	@(r0,r0),r0
! CHECK: mov.l @(r0,r0),r8 ! encoding: [0x0e,0x08]
! BE:    encoding: [0x08,0x0e]
	mov.l	@(r0,r0),r8
! CHECK: mov.l @(r0,r15),r15 ! encoding: [0xfe,0x0f]
! BE:    encoding: [0x0f,0xfe]
	mov.l	@(r0,r15),r15
! CHECK: mac.l @r0+,@r0+ ! encoding: [0x0f,0x00]
! BE:    encoding: [0x00,0x0f]
	mac.l	@r0+,@r0+
! CHECK: mac.l @r0+,@r8+ ! encoding: [0x0f,0x08]
! BE:    encoding: [0x08,0x0f]
	mac.l	@r0+,@r8+
! CHECK: mac.l @r15+,@r15+ ! encoding: [0xff,0x0f]
! BE:    encoding: [0x0f,0xff]
	mac.l	@r15+,@r15+
! CHECK: stc gbr,r0 ! encoding: [0x12,0x00]
! BE:    encoding: [0x00,0x12]
	stc	gbr,r0
! CHECK: stc gbr,r8 ! encoding: [0x12,0x08]
! BE:    encoding: [0x08,0x12]
	stc	gbr,r8
! CHECK: stc gbr,r15 ! encoding: [0x12,0x0f]
! BE:    encoding: [0x0f,0x12]
	stc	gbr,r15
! CHECK: sett ! encoding: [0x18,0x00]
! BE:    encoding: [0x00,0x18]
	sett
! CHECK: div0u ! encoding: [0x19,0x00]
! BE:    encoding: [0x00,0x19]
	div0u
! CHECK: sts macl,r0 ! encoding: [0x1a,0x00]
! BE:    encoding: [0x00,0x1a]
	sts	macl,r0
! CHECK: sts macl,r8 ! encoding: [0x1a,0x08]
! BE:    encoding: [0x08,0x1a]
	sts	macl,r8
! CHECK: sts macl,r15 ! encoding: [0x1a,0x0f]
! BE:    encoding: [0x0f,0x1a]
	sts	macl,r15
! CHECK: sleep ! encoding: [0x1b,0x00]
! BE:    encoding: [0x00,0x1b]
	sleep
! CHECK: stc vbr,r0 ! encoding: [0x22,0x00]
! BE:    encoding: [0x00,0x22]
	stc	vbr,r0
! CHECK: stc vbr,r8 ! encoding: [0x22,0x08]
! BE:    encoding: [0x08,0x22]
	stc	vbr,r8
! CHECK: stc vbr,r15 ! encoding: [0x22,0x0f]
! BE:    encoding: [0x0f,0x22]
	stc	vbr,r15
! CHECK: braf r0 ! encoding: [0x23,0x00]
! BE:    encoding: [0x00,0x23]
	braf	r0
! CHECK: braf r8 ! encoding: [0x23,0x08]
! BE:    encoding: [0x08,0x23]
	braf	r8
! CHECK: braf r15 ! encoding: [0x23,0x0f]
! BE:    encoding: [0x0f,0x23]
	braf	r15
! CHECK: clrmac ! encoding: [0x28,0x00]
! BE:    encoding: [0x00,0x28]
	clrmac
! CHECK: movt r0 ! encoding: [0x29,0x00]
! BE:    encoding: [0x00,0x29]
	movt	r0
! CHECK: movt r8 ! encoding: [0x29,0x08]
! BE:    encoding: [0x08,0x29]
	movt	r8
! CHECK: movt r15 ! encoding: [0x29,0x0f]
! BE:    encoding: [0x0f,0x29]
	movt	r15
! CHECK: sts pr,r0 ! encoding: [0x2a,0x00]
! BE:    encoding: [0x00,0x2a]
	sts	pr,r0
! CHECK: sts pr,r8 ! encoding: [0x2a,0x08]
! BE:    encoding: [0x08,0x2a]
	sts	pr,r8
! CHECK: sts pr,r15 ! encoding: [0x2a,0x0f]
! BE:    encoding: [0x0f,0x2a]
	sts	pr,r15
! CHECK: rte ! encoding: [0x2b,0x00]
! BE:    encoding: [0x00,0x2b]
	rte
! CHECK: stc ssr,r0 ! encoding: [0x32,0x00]
! BE:    encoding: [0x00,0x32]
	stc	ssr,r0
! CHECK: stc ssr,r8 ! encoding: [0x32,0x08]
! BE:    encoding: [0x08,0x32]
	stc	ssr,r8
! CHECK: stc ssr,r15 ! encoding: [0x32,0x0f]
! BE:    encoding: [0x0f,0x32]
	stc	ssr,r15
! CHECK: ldtlb ! encoding: [0x38,0x00]
! BE:    encoding: [0x00,0x38]
	ldtlb
! CHECK: stc sgr,r0 ! encoding: [0x3a,0x00]
! BE:    encoding: [0x00,0x3a]
	stc	sgr,r0
! CHECK: stc sgr,r8 ! encoding: [0x3a,0x08]
! BE:    encoding: [0x08,0x3a]
	stc	sgr,r8
! CHECK: stc sgr,r15 ! encoding: [0x3a,0x0f]
! BE:    encoding: [0x0f,0x3a]
	stc	sgr,r15
! CHECK: stc spc,r0 ! encoding: [0x42,0x00]
! BE:    encoding: [0x00,0x42]
	stc	spc,r0
! CHECK: stc spc,r8 ! encoding: [0x42,0x08]
! BE:    encoding: [0x08,0x42]
	stc	spc,r8
! CHECK: stc spc,r15 ! encoding: [0x42,0x0f]
! BE:    encoding: [0x0f,0x42]
	stc	spc,r15
! CHECK: clrs ! encoding: [0x48,0x00]
! BE:    encoding: [0x00,0x48]
	clrs
! CHECK: sets ! encoding: [0x58,0x00]
! BE:    encoding: [0x00,0x58]
	sets
! CHECK: sts fpul,r0 ! encoding: [0x5a,0x00]
! BE:    encoding: [0x00,0x5a]
	sts	fpul,r0
! CHECK: sts fpul,r8 ! encoding: [0x5a,0x08]
! BE:    encoding: [0x08,0x5a]
	sts	fpul,r8
! CHECK: sts fpul,r15 ! encoding: [0x5a,0x0f]
! BE:    encoding: [0x0f,0x5a]
	sts	fpul,r15
! CHECK: movli.l @r0,r0 ! encoding: [0x63,0x00]
! BE:    encoding: [0x00,0x63]
	movli.l	@r0,r0
! CHECK: movli.l @r8,r0 ! encoding: [0x63,0x08]
! BE:    encoding: [0x08,0x63]
	movli.l	@r8,r0
! CHECK: movli.l @r15,r0 ! encoding: [0x63,0x0f]
! BE:    encoding: [0x0f,0x63]
	movli.l	@r15,r0
! CHECK: sts fpscr,r0 ! encoding: [0x6a,0x00]
! BE:    encoding: [0x00,0x6a]
	sts	fpscr,r0
! CHECK: sts fpscr,r8 ! encoding: [0x6a,0x08]
! BE:    encoding: [0x08,0x6a]
	sts	fpscr,r8
! CHECK: sts fpscr,r15 ! encoding: [0x6a,0x0f]
! BE:    encoding: [0x0f,0x6a]
	sts	fpscr,r15
! CHECK: movco.l r0,@r0 ! encoding: [0x73,0x00]
! BE:    encoding: [0x00,0x73]
	movco.l	r0,@r0
! CHECK: movco.l r0,@r8 ! encoding: [0x73,0x08]
! BE:    encoding: [0x08,0x73]
	movco.l	r0,@r8
! CHECK: movco.l r0,@r15 ! encoding: [0x73,0x0f]
! BE:    encoding: [0x0f,0x73]
	movco.l	r0,@r15
! CHECK: stc r0_bank,r0 ! encoding: [0x82,0x00]
! BE:    encoding: [0x00,0x82]
	stc	r0_bank,r0
! CHECK: stc r0_bank,r8 ! encoding: [0x82,0x08]
! BE:    encoding: [0x08,0x82]
	stc	r0_bank,r8
! CHECK: stc r7_bank,r15 ! encoding: [0xf2,0x0f]
! BE:    encoding: [0x0f,0xf2]
	stc	r7_bank,r15
! CHECK: pref @r0 ! encoding: [0x83,0x00]
! BE:    encoding: [0x00,0x83]
	pref	@r0
! CHECK: pref @r8 ! encoding: [0x83,0x08]
! BE:    encoding: [0x08,0x83]
	pref	@r8
! CHECK: pref @r15 ! encoding: [0x83,0x0f]
! BE:    encoding: [0x0f,0x83]
	pref	@r15
! CHECK: ocbi @r0 ! encoding: [0x93,0x00]
! BE:    encoding: [0x00,0x93]
	ocbi	@r0
! CHECK: ocbi @r8 ! encoding: [0x93,0x08]
! BE:    encoding: [0x08,0x93]
	ocbi	@r8
! CHECK: ocbi @r15 ! encoding: [0x93,0x0f]
! BE:    encoding: [0x0f,0x93]
	ocbi	@r15
! CHECK: ocbp @r0 ! encoding: [0xa3,0x00]
! BE:    encoding: [0x00,0xa3]
	ocbp	@r0
! CHECK: ocbp @r8 ! encoding: [0xa3,0x08]
! BE:    encoding: [0x08,0xa3]
	ocbp	@r8
! CHECK: ocbp @r15 ! encoding: [0xa3,0x0f]
! BE:    encoding: [0x0f,0xa3]
	ocbp	@r15
! CHECK: synco ! encoding: [0xab,0x00]
! BE:    encoding: [0x00,0xab]
	synco
! CHECK: ocbwb @r0 ! encoding: [0xb3,0x00]
! BE:    encoding: [0x00,0xb3]
	ocbwb	@r0
! CHECK: ocbwb @r8 ! encoding: [0xb3,0x08]
! BE:    encoding: [0x08,0xb3]
	ocbwb	@r8
! CHECK: ocbwb @r15 ! encoding: [0xb3,0x0f]
! BE:    encoding: [0x0f,0xb3]
	ocbwb	@r15
! CHECK: movca.l r0,@r0 ! encoding: [0xc3,0x00]
! BE:    encoding: [0x00,0xc3]
	movca.l	r0,@r0
! CHECK: movca.l r0,@r8 ! encoding: [0xc3,0x08]
! BE:    encoding: [0x08,0xc3]
	movca.l	r0,@r8
! CHECK: movca.l r0,@r15 ! encoding: [0xc3,0x0f]
! BE:    encoding: [0x0f,0xc3]
	movca.l	r0,@r15
! CHECK: prefi @r0 ! encoding: [0xd3,0x00]
! BE:    encoding: [0x00,0xd3]
	prefi	@r0
! CHECK: prefi @r8 ! encoding: [0xd3,0x08]
! BE:    encoding: [0x08,0xd3]
	prefi	@r8
! CHECK: prefi @r15 ! encoding: [0xd3,0x0f]
! BE:    encoding: [0x0f,0xd3]
	prefi	@r15
! CHECK: icbi @r0 ! encoding: [0xe3,0x00]
! BE:    encoding: [0x00,0xe3]
	icbi	@r0
! CHECK: icbi @r8 ! encoding: [0xe3,0x08]
! BE:    encoding: [0x08,0xe3]
	icbi	@r8
! CHECK: icbi @r15 ! encoding: [0xe3,0x0f]
! BE:    encoding: [0x0f,0xe3]
	icbi	@r15
! CHECK: stc dbr,r0 ! encoding: [0xfa,0x00]
! BE:    encoding: [0x00,0xfa]
	stc	dbr,r0
! CHECK: stc dbr,r8 ! encoding: [0xfa,0x08]
! BE:    encoding: [0x08,0xfa]
	stc	dbr,r8
! CHECK: stc dbr,r15 ! encoding: [0xfa,0x0f]
! BE:    encoding: [0x0f,0xfa]
	stc	dbr,r15
! CHECK: mov.l r0,@(0,r0) ! encoding: [0x00,0x10]
! BE:    encoding: [0x10,0x00]
	mov.l	r0,@(0,r0)
! CHECK: mov.l r0,@(0,r8) ! encoding: [0x00,0x18]
! BE:    encoding: [0x18,0x00]
	mov.l	r0,@(0,r8)
! CHECK: mov.l r15,@(60,r15) ! encoding: [0xff,0x1f]
! BE:    encoding: [0x1f,0xff]
	mov.l	r15,@(60,r15)
! CHECK: mov.b r0,@r0 ! encoding: [0x00,0x20]
! BE:    encoding: [0x20,0x00]
	mov.b	r0,@r0
! CHECK: mov.b r0,@r8 ! encoding: [0x00,0x28]
! BE:    encoding: [0x28,0x00]
	mov.b	r0,@r8
! CHECK: mov.b r15,@r15 ! encoding: [0xf0,0x2f]
! BE:    encoding: [0x2f,0xf0]
	mov.b	r15,@r15
! CHECK: mov.w r0,@r0 ! encoding: [0x01,0x20]
! BE:    encoding: [0x20,0x01]
	mov.w	r0,@r0
! CHECK: mov.w r0,@r8 ! encoding: [0x01,0x28]
! BE:    encoding: [0x28,0x01]
	mov.w	r0,@r8
! CHECK: mov.w r15,@r15 ! encoding: [0xf1,0x2f]
! BE:    encoding: [0x2f,0xf1]
	mov.w	r15,@r15
! CHECK: mov.l r0,@r0 ! encoding: [0x02,0x20]
! BE:    encoding: [0x20,0x02]
	mov.l	r0,@r0
! CHECK: mov.l r0,@r8 ! encoding: [0x02,0x28]
! BE:    encoding: [0x28,0x02]
	mov.l	r0,@r8
! CHECK: mov.l r15,@r15 ! encoding: [0xf2,0x2f]
! BE:    encoding: [0x2f,0xf2]
	mov.l	r15,@r15
! CHECK: mov.b r0,@-r0 ! encoding: [0x04,0x20]
! BE:    encoding: [0x20,0x04]
	mov.b	r0,@-r0
! CHECK: mov.b r0,@-r8 ! encoding: [0x04,0x28]
! BE:    encoding: [0x28,0x04]
	mov.b	r0,@-r8
! CHECK: mov.b r15,@-r15 ! encoding: [0xf4,0x2f]
! BE:    encoding: [0x2f,0xf4]
	mov.b	r15,@-r15
! CHECK: mov.w r0,@-r0 ! encoding: [0x05,0x20]
! BE:    encoding: [0x20,0x05]
	mov.w	r0,@-r0
! CHECK: mov.w r0,@-r8 ! encoding: [0x05,0x28]
! BE:    encoding: [0x28,0x05]
	mov.w	r0,@-r8
! CHECK: mov.w r15,@-r15 ! encoding: [0xf5,0x2f]
! BE:    encoding: [0x2f,0xf5]
	mov.w	r15,@-r15
! CHECK: mov.l r0,@-r0 ! encoding: [0x06,0x20]
! BE:    encoding: [0x20,0x06]
	mov.l	r0,@-r0
! CHECK: mov.l r0,@-r8 ! encoding: [0x06,0x28]
! BE:    encoding: [0x28,0x06]
	mov.l	r0,@-r8
! CHECK: mov.l r15,@-r15 ! encoding: [0xf6,0x2f]
! BE:    encoding: [0x2f,0xf6]
	mov.l	r15,@-r15
! CHECK: div0s r0,r0 ! encoding: [0x07,0x20]
! BE:    encoding: [0x20,0x07]
	div0s	r0,r0
! CHECK: div0s r0,r8 ! encoding: [0x07,0x28]
! BE:    encoding: [0x28,0x07]
	div0s	r0,r8
! CHECK: div0s r15,r15 ! encoding: [0xf7,0x2f]
! BE:    encoding: [0x2f,0xf7]
	div0s	r15,r15
! CHECK: tst r0,r0 ! encoding: [0x08,0x20]
! BE:    encoding: [0x20,0x08]
	tst	r0,r0
! CHECK: tst r0,r8 ! encoding: [0x08,0x28]
! BE:    encoding: [0x28,0x08]
	tst	r0,r8
! CHECK: tst r15,r15 ! encoding: [0xf8,0x2f]
! BE:    encoding: [0x2f,0xf8]
	tst	r15,r15
! CHECK: and r0,r0 ! encoding: [0x09,0x20]
! BE:    encoding: [0x20,0x09]
	and	r0,r0
! CHECK: and r0,r8 ! encoding: [0x09,0x28]
! BE:    encoding: [0x28,0x09]
	and	r0,r8
! CHECK: and r15,r15 ! encoding: [0xf9,0x2f]
! BE:    encoding: [0x2f,0xf9]
	and	r15,r15
! CHECK: xor r0,r0 ! encoding: [0x0a,0x20]
! BE:    encoding: [0x20,0x0a]
	xor	r0,r0
! CHECK: xor r0,r8 ! encoding: [0x0a,0x28]
! BE:    encoding: [0x28,0x0a]
	xor	r0,r8
! CHECK: xor r15,r15 ! encoding: [0xfa,0x2f]
! BE:    encoding: [0x2f,0xfa]
	xor	r15,r15
! CHECK: or r0,r0 ! encoding: [0x0b,0x20]
! BE:    encoding: [0x20,0x0b]
	or	r0,r0
! CHECK: or r0,r8 ! encoding: [0x0b,0x28]
! BE:    encoding: [0x28,0x0b]
	or	r0,r8
! CHECK: or r15,r15 ! encoding: [0xfb,0x2f]
! BE:    encoding: [0x2f,0xfb]
	or	r15,r15
! CHECK: cmp/str r0,r0 ! encoding: [0x0c,0x20]
! BE:    encoding: [0x20,0x0c]
	cmp/str	r0,r0
! CHECK: cmp/str r0,r8 ! encoding: [0x0c,0x28]
! BE:    encoding: [0x28,0x0c]
	cmp/str	r0,r8
! CHECK: cmp/str r15,r15 ! encoding: [0xfc,0x2f]
! BE:    encoding: [0x2f,0xfc]
	cmp/str	r15,r15
! CHECK: xtrct r0,r0 ! encoding: [0x0d,0x20]
! BE:    encoding: [0x20,0x0d]
	xtrct	r0,r0
! CHECK: xtrct r0,r8 ! encoding: [0x0d,0x28]
! BE:    encoding: [0x28,0x0d]
	xtrct	r0,r8
! CHECK: xtrct r15,r15 ! encoding: [0xfd,0x2f]
! BE:    encoding: [0x2f,0xfd]
	xtrct	r15,r15
! CHECK: mulu.w r0,r0 ! encoding: [0x0e,0x20]
! BE:    encoding: [0x20,0x0e]
	mulu.w	r0,r0
! CHECK: mulu.w r0,r8 ! encoding: [0x0e,0x28]
! BE:    encoding: [0x28,0x0e]
	mulu.w	r0,r8
! CHECK: mulu.w r15,r15 ! encoding: [0xfe,0x2f]
! BE:    encoding: [0x2f,0xfe]
	mulu.w	r15,r15
! CHECK: muls.w r0,r0 ! encoding: [0x0f,0x20]
! BE:    encoding: [0x20,0x0f]
	muls.w	r0,r0
! CHECK: muls.w r0,r8 ! encoding: [0x0f,0x28]
! BE:    encoding: [0x28,0x0f]
	muls.w	r0,r8
! CHECK: muls.w r15,r15 ! encoding: [0xff,0x2f]
! BE:    encoding: [0x2f,0xff]
	muls.w	r15,r15
! CHECK: cmp/eq r0,r0 ! encoding: [0x00,0x30]
! BE:    encoding: [0x30,0x00]
	cmp/eq	r0,r0
! CHECK: cmp/eq r0,r8 ! encoding: [0x00,0x38]
! BE:    encoding: [0x38,0x00]
	cmp/eq	r0,r8
! CHECK: cmp/eq r15,r15 ! encoding: [0xf0,0x3f]
! BE:    encoding: [0x3f,0xf0]
	cmp/eq	r15,r15
! CHECK: cmp/hs r0,r0 ! encoding: [0x02,0x30]
! BE:    encoding: [0x30,0x02]
	cmp/hs	r0,r0
! CHECK: cmp/hs r0,r8 ! encoding: [0x02,0x38]
! BE:    encoding: [0x38,0x02]
	cmp/hs	r0,r8
! CHECK: cmp/hs r15,r15 ! encoding: [0xf2,0x3f]
! BE:    encoding: [0x3f,0xf2]
	cmp/hs	r15,r15
! CHECK: cmp/ge r0,r0 ! encoding: [0x03,0x30]
! BE:    encoding: [0x30,0x03]
	cmp/ge	r0,r0
! CHECK: cmp/ge r0,r8 ! encoding: [0x03,0x38]
! BE:    encoding: [0x38,0x03]
	cmp/ge	r0,r8
! CHECK: cmp/ge r15,r15 ! encoding: [0xf3,0x3f]
! BE:    encoding: [0x3f,0xf3]
	cmp/ge	r15,r15
! CHECK: div1 r0,r0 ! encoding: [0x04,0x30]
! BE:    encoding: [0x30,0x04]
	div1	r0,r0
! CHECK: div1 r0,r8 ! encoding: [0x04,0x38]
! BE:    encoding: [0x38,0x04]
	div1	r0,r8
! CHECK: div1 r15,r15 ! encoding: [0xf4,0x3f]
! BE:    encoding: [0x3f,0xf4]
	div1	r15,r15
! CHECK: dmulu.l r0,r0 ! encoding: [0x05,0x30]
! BE:    encoding: [0x30,0x05]
	dmulu.l	r0,r0
! CHECK: dmulu.l r0,r8 ! encoding: [0x05,0x38]
! BE:    encoding: [0x38,0x05]
	dmulu.l	r0,r8
! CHECK: dmulu.l r15,r15 ! encoding: [0xf5,0x3f]
! BE:    encoding: [0x3f,0xf5]
	dmulu.l	r15,r15
! CHECK: cmp/hi r0,r0 ! encoding: [0x06,0x30]
! BE:    encoding: [0x30,0x06]
	cmp/hi	r0,r0
! CHECK: cmp/hi r0,r8 ! encoding: [0x06,0x38]
! BE:    encoding: [0x38,0x06]
	cmp/hi	r0,r8
! CHECK: cmp/hi r15,r15 ! encoding: [0xf6,0x3f]
! BE:    encoding: [0x3f,0xf6]
	cmp/hi	r15,r15
! CHECK: cmp/gt r0,r0 ! encoding: [0x07,0x30]
! BE:    encoding: [0x30,0x07]
	cmp/gt	r0,r0
! CHECK: cmp/gt r0,r8 ! encoding: [0x07,0x38]
! BE:    encoding: [0x38,0x07]
	cmp/gt	r0,r8
! CHECK: cmp/gt r15,r15 ! encoding: [0xf7,0x3f]
! BE:    encoding: [0x3f,0xf7]
	cmp/gt	r15,r15
! CHECK: sub r0,r0 ! encoding: [0x08,0x30]
! BE:    encoding: [0x30,0x08]
	sub	r0,r0
! CHECK: sub r0,r8 ! encoding: [0x08,0x38]
! BE:    encoding: [0x38,0x08]
	sub	r0,r8
! CHECK: sub r15,r15 ! encoding: [0xf8,0x3f]
! BE:    encoding: [0x3f,0xf8]
	sub	r15,r15
! CHECK: subc r0,r0 ! encoding: [0x0a,0x30]
! BE:    encoding: [0x30,0x0a]
	subc	r0,r0
! CHECK: subc r0,r8 ! encoding: [0x0a,0x38]
! BE:    encoding: [0x38,0x0a]
	subc	r0,r8
! CHECK: subc r15,r15 ! encoding: [0xfa,0x3f]
! BE:    encoding: [0x3f,0xfa]
	subc	r15,r15
! CHECK: subv r0,r0 ! encoding: [0x0b,0x30]
! BE:    encoding: [0x30,0x0b]
	subv	r0,r0
! CHECK: subv r0,r8 ! encoding: [0x0b,0x38]
! BE:    encoding: [0x38,0x0b]
	subv	r0,r8
! CHECK: subv r15,r15 ! encoding: [0xfb,0x3f]
! BE:    encoding: [0x3f,0xfb]
	subv	r15,r15
! CHECK: add r0,r0 ! encoding: [0x0c,0x30]
! BE:    encoding: [0x30,0x0c]
	add	r0,r0
! CHECK: add r0,r8 ! encoding: [0x0c,0x38]
! BE:    encoding: [0x38,0x0c]
	add	r0,r8
! CHECK: add r15,r15 ! encoding: [0xfc,0x3f]
! BE:    encoding: [0x3f,0xfc]
	add	r15,r15
! CHECK: dmuls.l r0,r0 ! encoding: [0x0d,0x30]
! BE:    encoding: [0x30,0x0d]
	dmuls.l	r0,r0
! CHECK: dmuls.l r0,r8 ! encoding: [0x0d,0x38]
! BE:    encoding: [0x38,0x0d]
	dmuls.l	r0,r8
! CHECK: dmuls.l r15,r15 ! encoding: [0xfd,0x3f]
! BE:    encoding: [0x3f,0xfd]
	dmuls.l	r15,r15
! CHECK: addc r0,r0 ! encoding: [0x0e,0x30]
! BE:    encoding: [0x30,0x0e]
	addc	r0,r0
! CHECK: addc r0,r8 ! encoding: [0x0e,0x38]
! BE:    encoding: [0x38,0x0e]
	addc	r0,r8
! CHECK: addc r15,r15 ! encoding: [0xfe,0x3f]
! BE:    encoding: [0x3f,0xfe]
	addc	r15,r15
! CHECK: addv r0,r0 ! encoding: [0x0f,0x30]
! BE:    encoding: [0x30,0x0f]
	addv	r0,r0
! CHECK: addv r0,r8 ! encoding: [0x0f,0x38]
! BE:    encoding: [0x38,0x0f]
	addv	r0,r8
! CHECK: addv r15,r15 ! encoding: [0xff,0x3f]
! BE:    encoding: [0x3f,0xff]
	addv	r15,r15
! CHECK: shll r0 ! encoding: [0x00,0x40]
! BE:    encoding: [0x40,0x00]
	shll	r0
! CHECK: shll r8 ! encoding: [0x00,0x48]
! BE:    encoding: [0x48,0x00]
	shll	r8
! CHECK: shll r15 ! encoding: [0x00,0x4f]
! BE:    encoding: [0x4f,0x00]
	shll	r15
! CHECK: shlr r0 ! encoding: [0x01,0x40]
! BE:    encoding: [0x40,0x01]
	shlr	r0
! CHECK: shlr r8 ! encoding: [0x01,0x48]
! BE:    encoding: [0x48,0x01]
	shlr	r8
! CHECK: shlr r15 ! encoding: [0x01,0x4f]
! BE:    encoding: [0x4f,0x01]
	shlr	r15
! CHECK: sts.l mach,@-r0 ! encoding: [0x02,0x40]
! BE:    encoding: [0x40,0x02]
	sts.l	mach,@-r0
! CHECK: sts.l mach,@-r8 ! encoding: [0x02,0x48]
! BE:    encoding: [0x48,0x02]
	sts.l	mach,@-r8
! CHECK: sts.l mach,@-r15 ! encoding: [0x02,0x4f]
! BE:    encoding: [0x4f,0x02]
	sts.l	mach,@-r15
! CHECK: stc.l sr,@-r0 ! encoding: [0x03,0x40]
! BE:    encoding: [0x40,0x03]
	stc.l	sr,@-r0
! CHECK: stc.l sr,@-r8 ! encoding: [0x03,0x48]
! BE:    encoding: [0x48,0x03]
	stc.l	sr,@-r8
! CHECK: stc.l sr,@-r15 ! encoding: [0x03,0x4f]
! BE:    encoding: [0x4f,0x03]
	stc.l	sr,@-r15
! CHECK: rotl r0 ! encoding: [0x04,0x40]
! BE:    encoding: [0x40,0x04]
	rotl	r0
! CHECK: rotl r8 ! encoding: [0x04,0x48]
! BE:    encoding: [0x48,0x04]
	rotl	r8
! CHECK: rotl r15 ! encoding: [0x04,0x4f]
! BE:    encoding: [0x4f,0x04]
	rotl	r15
! CHECK: rotr r0 ! encoding: [0x05,0x40]
! BE:    encoding: [0x40,0x05]
	rotr	r0
! CHECK: rotr r8 ! encoding: [0x05,0x48]
! BE:    encoding: [0x48,0x05]
	rotr	r8
! CHECK: rotr r15 ! encoding: [0x05,0x4f]
! BE:    encoding: [0x4f,0x05]
	rotr	r15
! CHECK: lds.l @r0+,mach ! encoding: [0x06,0x40]
! BE:    encoding: [0x40,0x06]
	lds.l	@r0+,mach
! CHECK: lds.l @r8+,mach ! encoding: [0x06,0x48]
! BE:    encoding: [0x48,0x06]
	lds.l	@r8+,mach
! CHECK: lds.l @r15+,mach ! encoding: [0x06,0x4f]
! BE:    encoding: [0x4f,0x06]
	lds.l	@r15+,mach
! CHECK: ldc.l @r0+,sr ! encoding: [0x07,0x40]
! BE:    encoding: [0x40,0x07]
	ldc.l	@r0+,sr
! CHECK: ldc.l @r8+,sr ! encoding: [0x07,0x48]
! BE:    encoding: [0x48,0x07]
	ldc.l	@r8+,sr
! CHECK: ldc.l @r15+,sr ! encoding: [0x07,0x4f]
! BE:    encoding: [0x4f,0x07]
	ldc.l	@r15+,sr
! CHECK: shll2 r0 ! encoding: [0x08,0x40]
! BE:    encoding: [0x40,0x08]
	shll2	r0
! CHECK: shll2 r8 ! encoding: [0x08,0x48]
! BE:    encoding: [0x48,0x08]
	shll2	r8
! CHECK: shll2 r15 ! encoding: [0x08,0x4f]
! BE:    encoding: [0x4f,0x08]
	shll2	r15
! CHECK: shlr2 r0 ! encoding: [0x09,0x40]
! BE:    encoding: [0x40,0x09]
	shlr2	r0
! CHECK: shlr2 r8 ! encoding: [0x09,0x48]
! BE:    encoding: [0x48,0x09]
	shlr2	r8
! CHECK: shlr2 r15 ! encoding: [0x09,0x4f]
! BE:    encoding: [0x4f,0x09]
	shlr2	r15
! CHECK: lds r0,mach ! encoding: [0x0a,0x40]
! BE:    encoding: [0x40,0x0a]
	lds	r0,mach
! CHECK: lds r8,mach ! encoding: [0x0a,0x48]
! BE:    encoding: [0x48,0x0a]
	lds	r8,mach
! CHECK: lds r15,mach ! encoding: [0x0a,0x4f]
! BE:    encoding: [0x4f,0x0a]
	lds	r15,mach
! CHECK: jsr @r0 ! encoding: [0x0b,0x40]
! BE:    encoding: [0x40,0x0b]
	jsr	@r0
! CHECK: jsr @r8 ! encoding: [0x0b,0x48]
! BE:    encoding: [0x48,0x0b]
	jsr	@r8
! CHECK: jsr @r15 ! encoding: [0x0b,0x4f]
! BE:    encoding: [0x4f,0x0b]
	jsr	@r15
! CHECK: shad r0,r0 ! encoding: [0x0c,0x40]
! BE:    encoding: [0x40,0x0c]
	shad	r0,r0
! CHECK: shad r0,r8 ! encoding: [0x0c,0x48]
! BE:    encoding: [0x48,0x0c]
	shad	r0,r8
! CHECK: shad r15,r15 ! encoding: [0xfc,0x4f]
! BE:    encoding: [0x4f,0xfc]
	shad	r15,r15
! CHECK: shld r0,r0 ! encoding: [0x0d,0x40]
! BE:    encoding: [0x40,0x0d]
	shld	r0,r0
! CHECK: shld r0,r8 ! encoding: [0x0d,0x48]
! BE:    encoding: [0x48,0x0d]
	shld	r0,r8
! CHECK: shld r15,r15 ! encoding: [0xfd,0x4f]
! BE:    encoding: [0x4f,0xfd]
	shld	r15,r15
! CHECK: ldc r0,sr ! encoding: [0x0e,0x40]
! BE:    encoding: [0x40,0x0e]
	ldc	r0,sr
! CHECK: ldc r8,sr ! encoding: [0x0e,0x48]
! BE:    encoding: [0x48,0x0e]
	ldc	r8,sr
! CHECK: ldc r15,sr ! encoding: [0x0e,0x4f]
! BE:    encoding: [0x4f,0x0e]
	ldc	r15,sr
! CHECK: mac.w @r0+,@r0+ ! encoding: [0x0f,0x40]
! BE:    encoding: [0x40,0x0f]
	mac.w	@r0+,@r0+
! CHECK: mac.w @r0+,@r8+ ! encoding: [0x0f,0x48]
! BE:    encoding: [0x48,0x0f]
	mac.w	@r0+,@r8+
! CHECK: mac.w @r15+,@r15+ ! encoding: [0xff,0x4f]
! BE:    encoding: [0x4f,0xff]
	mac.w	@r15+,@r15+
! CHECK: dt r0 ! encoding: [0x10,0x40]
! BE:    encoding: [0x40,0x10]
	dt	r0
! CHECK: dt r8 ! encoding: [0x10,0x48]
! BE:    encoding: [0x48,0x10]
	dt	r8
! CHECK: dt r15 ! encoding: [0x10,0x4f]
! BE:    encoding: [0x4f,0x10]
	dt	r15
! CHECK: cmp/pz r0 ! encoding: [0x11,0x40]
! BE:    encoding: [0x40,0x11]
	cmp/pz	r0
! CHECK: cmp/pz r8 ! encoding: [0x11,0x48]
! BE:    encoding: [0x48,0x11]
	cmp/pz	r8
! CHECK: cmp/pz r15 ! encoding: [0x11,0x4f]
! BE:    encoding: [0x4f,0x11]
	cmp/pz	r15
! CHECK: sts.l macl,@-r0 ! encoding: [0x12,0x40]
! BE:    encoding: [0x40,0x12]
	sts.l	macl,@-r0
! CHECK: sts.l macl,@-r8 ! encoding: [0x12,0x48]
! BE:    encoding: [0x48,0x12]
	sts.l	macl,@-r8
! CHECK: sts.l macl,@-r15 ! encoding: [0x12,0x4f]
! BE:    encoding: [0x4f,0x12]
	sts.l	macl,@-r15
! CHECK: stc.l gbr,@-r0 ! encoding: [0x13,0x40]
! BE:    encoding: [0x40,0x13]
	stc.l	gbr,@-r0
! CHECK: stc.l gbr,@-r8 ! encoding: [0x13,0x48]
! BE:    encoding: [0x48,0x13]
	stc.l	gbr,@-r8
! CHECK: stc.l gbr,@-r15 ! encoding: [0x13,0x4f]
! BE:    encoding: [0x4f,0x13]
	stc.l	gbr,@-r15
! CHECK: cmp/pl r0 ! encoding: [0x15,0x40]
! BE:    encoding: [0x40,0x15]
	cmp/pl	r0
! CHECK: cmp/pl r8 ! encoding: [0x15,0x48]
! BE:    encoding: [0x48,0x15]
	cmp/pl	r8
! CHECK: cmp/pl r15 ! encoding: [0x15,0x4f]
! BE:    encoding: [0x4f,0x15]
	cmp/pl	r15
! CHECK: lds.l @r0+,macl ! encoding: [0x16,0x40]
! BE:    encoding: [0x40,0x16]
	lds.l	@r0+,macl
! CHECK: lds.l @r8+,macl ! encoding: [0x16,0x48]
! BE:    encoding: [0x48,0x16]
	lds.l	@r8+,macl
! CHECK: lds.l @r15+,macl ! encoding: [0x16,0x4f]
! BE:    encoding: [0x4f,0x16]
	lds.l	@r15+,macl
! CHECK: ldc.l @r0+,gbr ! encoding: [0x17,0x40]
! BE:    encoding: [0x40,0x17]
	ldc.l	@r0+,gbr
! CHECK: ldc.l @r8+,gbr ! encoding: [0x17,0x48]
! BE:    encoding: [0x48,0x17]
	ldc.l	@r8+,gbr
! CHECK: ldc.l @r15+,gbr ! encoding: [0x17,0x4f]
! BE:    encoding: [0x4f,0x17]
	ldc.l	@r15+,gbr
! CHECK: shll8 r0 ! encoding: [0x18,0x40]
! BE:    encoding: [0x40,0x18]
	shll8	r0
! CHECK: shll8 r8 ! encoding: [0x18,0x48]
! BE:    encoding: [0x48,0x18]
	shll8	r8
! CHECK: shll8 r15 ! encoding: [0x18,0x4f]
! BE:    encoding: [0x4f,0x18]
	shll8	r15
! CHECK: shlr8 r0 ! encoding: [0x19,0x40]
! BE:    encoding: [0x40,0x19]
	shlr8	r0
! CHECK: shlr8 r8 ! encoding: [0x19,0x48]
! BE:    encoding: [0x48,0x19]
	shlr8	r8
! CHECK: shlr8 r15 ! encoding: [0x19,0x4f]
! BE:    encoding: [0x4f,0x19]
	shlr8	r15
! CHECK: lds r0,macl ! encoding: [0x1a,0x40]
! BE:    encoding: [0x40,0x1a]
	lds	r0,macl
! CHECK: lds r8,macl ! encoding: [0x1a,0x48]
! BE:    encoding: [0x48,0x1a]
	lds	r8,macl
! CHECK: lds r15,macl ! encoding: [0x1a,0x4f]
! BE:    encoding: [0x4f,0x1a]
	lds	r15,macl
! CHECK: tas.b @r0 ! encoding: [0x1b,0x40]
! BE:    encoding: [0x40,0x1b]
	tas.b	@r0
! CHECK: tas.b @r8 ! encoding: [0x1b,0x48]
! BE:    encoding: [0x48,0x1b]
	tas.b	@r8
! CHECK: tas.b @r15 ! encoding: [0x1b,0x4f]
! BE:    encoding: [0x4f,0x1b]
	tas.b	@r15
! CHECK: ldc r0,gbr ! encoding: [0x1e,0x40]
! BE:    encoding: [0x40,0x1e]
	ldc	r0,gbr
! CHECK: ldc r8,gbr ! encoding: [0x1e,0x48]
! BE:    encoding: [0x48,0x1e]
	ldc	r8,gbr
! CHECK: ldc r15,gbr ! encoding: [0x1e,0x4f]
! BE:    encoding: [0x4f,0x1e]
	ldc	r15,gbr
! CHECK: shal r0 ! encoding: [0x20,0x40]
! BE:    encoding: [0x40,0x20]
	shal	r0
! CHECK: shal r8 ! encoding: [0x20,0x48]
! BE:    encoding: [0x48,0x20]
	shal	r8
! CHECK: shal r15 ! encoding: [0x20,0x4f]
! BE:    encoding: [0x4f,0x20]
	shal	r15
! CHECK: shar r0 ! encoding: [0x21,0x40]
! BE:    encoding: [0x40,0x21]
	shar	r0
! CHECK: shar r8 ! encoding: [0x21,0x48]
! BE:    encoding: [0x48,0x21]
	shar	r8
! CHECK: shar r15 ! encoding: [0x21,0x4f]
! BE:    encoding: [0x4f,0x21]
	shar	r15
! CHECK: sts.l pr,@-r0 ! encoding: [0x22,0x40]
! BE:    encoding: [0x40,0x22]
	sts.l	pr,@-r0
! CHECK: sts.l pr,@-r8 ! encoding: [0x22,0x48]
! BE:    encoding: [0x48,0x22]
	sts.l	pr,@-r8
! CHECK: sts.l pr,@-r15 ! encoding: [0x22,0x4f]
! BE:    encoding: [0x4f,0x22]
	sts.l	pr,@-r15
! CHECK: stc.l vbr,@-r0 ! encoding: [0x23,0x40]
! BE:    encoding: [0x40,0x23]
	stc.l	vbr,@-r0
! CHECK: stc.l vbr,@-r8 ! encoding: [0x23,0x48]
! BE:    encoding: [0x48,0x23]
	stc.l	vbr,@-r8
! CHECK: stc.l vbr,@-r15 ! encoding: [0x23,0x4f]
! BE:    encoding: [0x4f,0x23]
	stc.l	vbr,@-r15
! CHECK: rotcl r0 ! encoding: [0x24,0x40]
! BE:    encoding: [0x40,0x24]
	rotcl	r0
! CHECK: rotcl r8 ! encoding: [0x24,0x48]
! BE:    encoding: [0x48,0x24]
	rotcl	r8
! CHECK: rotcl r15 ! encoding: [0x24,0x4f]
! BE:    encoding: [0x4f,0x24]
	rotcl	r15
! CHECK: rotcr r0 ! encoding: [0x25,0x40]
! BE:    encoding: [0x40,0x25]
	rotcr	r0
! CHECK: rotcr r8 ! encoding: [0x25,0x48]
! BE:    encoding: [0x48,0x25]
	rotcr	r8
! CHECK: rotcr r15 ! encoding: [0x25,0x4f]
! BE:    encoding: [0x4f,0x25]
	rotcr	r15
! CHECK: lds.l @r0+,pr ! encoding: [0x26,0x40]
! BE:    encoding: [0x40,0x26]
	lds.l	@r0+,pr
! CHECK: lds.l @r8+,pr ! encoding: [0x26,0x48]
! BE:    encoding: [0x48,0x26]
	lds.l	@r8+,pr
! CHECK: lds.l @r15+,pr ! encoding: [0x26,0x4f]
! BE:    encoding: [0x4f,0x26]
	lds.l	@r15+,pr
! CHECK: ldc.l @r0+,vbr ! encoding: [0x27,0x40]
! BE:    encoding: [0x40,0x27]
	ldc.l	@r0+,vbr
! CHECK: ldc.l @r8+,vbr ! encoding: [0x27,0x48]
! BE:    encoding: [0x48,0x27]
	ldc.l	@r8+,vbr
! CHECK: ldc.l @r15+,vbr ! encoding: [0x27,0x4f]
! BE:    encoding: [0x4f,0x27]
	ldc.l	@r15+,vbr
! CHECK: shll16 r0 ! encoding: [0x28,0x40]
! BE:    encoding: [0x40,0x28]
	shll16	r0
! CHECK: shll16 r8 ! encoding: [0x28,0x48]
! BE:    encoding: [0x48,0x28]
	shll16	r8
! CHECK: shll16 r15 ! encoding: [0x28,0x4f]
! BE:    encoding: [0x4f,0x28]
	shll16	r15
! CHECK: shlr16 r0 ! encoding: [0x29,0x40]
! BE:    encoding: [0x40,0x29]
	shlr16	r0
! CHECK: shlr16 r8 ! encoding: [0x29,0x48]
! BE:    encoding: [0x48,0x29]
	shlr16	r8
! CHECK: shlr16 r15 ! encoding: [0x29,0x4f]
! BE:    encoding: [0x4f,0x29]
	shlr16	r15
! CHECK: lds r0,pr ! encoding: [0x2a,0x40]
! BE:    encoding: [0x40,0x2a]
	lds	r0,pr
! CHECK: lds r8,pr ! encoding: [0x2a,0x48]
! BE:    encoding: [0x48,0x2a]
	lds	r8,pr
! CHECK: lds r15,pr ! encoding: [0x2a,0x4f]
! BE:    encoding: [0x4f,0x2a]
	lds	r15,pr
! CHECK: jmp @r0 ! encoding: [0x2b,0x40]
! BE:    encoding: [0x40,0x2b]
	jmp	@r0
! CHECK: jmp @r8 ! encoding: [0x2b,0x48]
! BE:    encoding: [0x48,0x2b]
	jmp	@r8
! CHECK: jmp @r15 ! encoding: [0x2b,0x4f]
! BE:    encoding: [0x4f,0x2b]
	jmp	@r15
! CHECK: ldc r0,vbr ! encoding: [0x2e,0x40]
! BE:    encoding: [0x40,0x2e]
	ldc	r0,vbr
! CHECK: ldc r8,vbr ! encoding: [0x2e,0x48]
! BE:    encoding: [0x48,0x2e]
	ldc	r8,vbr
! CHECK: ldc r15,vbr ! encoding: [0x2e,0x4f]
! BE:    encoding: [0x4f,0x2e]
	ldc	r15,vbr
! CHECK: stc.l sgr,@-r0 ! encoding: [0x32,0x40]
! BE:    encoding: [0x40,0x32]
	stc.l	sgr,@-r0
! CHECK: stc.l sgr,@-r8 ! encoding: [0x32,0x48]
! BE:    encoding: [0x48,0x32]
	stc.l	sgr,@-r8
! CHECK: stc.l sgr,@-r15 ! encoding: [0x32,0x4f]
! BE:    encoding: [0x4f,0x32]
	stc.l	sgr,@-r15
! CHECK: stc.l ssr,@-r0 ! encoding: [0x33,0x40]
! BE:    encoding: [0x40,0x33]
	stc.l	ssr,@-r0
! CHECK: stc.l ssr,@-r8 ! encoding: [0x33,0x48]
! BE:    encoding: [0x48,0x33]
	stc.l	ssr,@-r8
! CHECK: stc.l ssr,@-r15 ! encoding: [0x33,0x4f]
! BE:    encoding: [0x4f,0x33]
	stc.l	ssr,@-r15
! CHECK: ldc.l @r0+,sgr ! encoding: [0x36,0x40]
! BE:    encoding: [0x40,0x36]
	ldc.l	@r0+,sgr
! CHECK: ldc.l @r8+,sgr ! encoding: [0x36,0x48]
! BE:    encoding: [0x48,0x36]
	ldc.l	@r8+,sgr
! CHECK: ldc.l @r15+,sgr ! encoding: [0x36,0x4f]
! BE:    encoding: [0x4f,0x36]
	ldc.l	@r15+,sgr
! CHECK: ldc.l @r0+,ssr ! encoding: [0x37,0x40]
! BE:    encoding: [0x40,0x37]
	ldc.l	@r0+,ssr
! CHECK: ldc.l @r8+,ssr ! encoding: [0x37,0x48]
! BE:    encoding: [0x48,0x37]
	ldc.l	@r8+,ssr
! CHECK: ldc.l @r15+,ssr ! encoding: [0x37,0x4f]
! BE:    encoding: [0x4f,0x37]
	ldc.l	@r15+,ssr
! CHECK: ldc r0,sgr ! encoding: [0x3a,0x40]
! BE:    encoding: [0x40,0x3a]
	ldc	r0,sgr
! CHECK: ldc r8,sgr ! encoding: [0x3a,0x48]
! BE:    encoding: [0x48,0x3a]
	ldc	r8,sgr
! CHECK: ldc r15,sgr ! encoding: [0x3a,0x4f]
! BE:    encoding: [0x4f,0x3a]
	ldc	r15,sgr
! CHECK: ldc r0,ssr ! encoding: [0x3e,0x40]
! BE:    encoding: [0x40,0x3e]
	ldc	r0,ssr
! CHECK: ldc r8,ssr ! encoding: [0x3e,0x48]
! BE:    encoding: [0x48,0x3e]
	ldc	r8,ssr
! CHECK: ldc r15,ssr ! encoding: [0x3e,0x4f]
! BE:    encoding: [0x4f,0x3e]
	ldc	r15,ssr
! CHECK: stc.l spc,@-r0 ! encoding: [0x43,0x40]
! BE:    encoding: [0x40,0x43]
	stc.l	spc,@-r0
! CHECK: stc.l spc,@-r8 ! encoding: [0x43,0x48]
! BE:    encoding: [0x48,0x43]
	stc.l	spc,@-r8
! CHECK: stc.l spc,@-r15 ! encoding: [0x43,0x4f]
! BE:    encoding: [0x4f,0x43]
	stc.l	spc,@-r15
! CHECK: ldc.l @r0+,spc ! encoding: [0x47,0x40]
! BE:    encoding: [0x40,0x47]
	ldc.l	@r0+,spc
! CHECK: ldc.l @r8+,spc ! encoding: [0x47,0x48]
! BE:    encoding: [0x48,0x47]
	ldc.l	@r8+,spc
! CHECK: ldc.l @r15+,spc ! encoding: [0x47,0x4f]
! BE:    encoding: [0x4f,0x47]
	ldc.l	@r15+,spc
! CHECK: ldc r0,spc ! encoding: [0x4e,0x40]
! BE:    encoding: [0x40,0x4e]
	ldc	r0,spc
! CHECK: ldc r8,spc ! encoding: [0x4e,0x48]
! BE:    encoding: [0x48,0x4e]
	ldc	r8,spc
! CHECK: ldc r15,spc ! encoding: [0x4e,0x4f]
! BE:    encoding: [0x4f,0x4e]
	ldc	r15,spc
! CHECK: sts.l fpul,@-r0 ! encoding: [0x52,0x40]
! BE:    encoding: [0x40,0x52]
	sts.l	fpul,@-r0
! CHECK: sts.l fpul,@-r8 ! encoding: [0x52,0x48]
! BE:    encoding: [0x48,0x52]
	sts.l	fpul,@-r8
! CHECK: sts.l fpul,@-r15 ! encoding: [0x52,0x4f]
! BE:    encoding: [0x4f,0x52]
	sts.l	fpul,@-r15
! CHECK: lds.l @r0+,fpul ! encoding: [0x56,0x40]
! BE:    encoding: [0x40,0x56]
	lds.l	@r0+,fpul
! CHECK: lds.l @r8+,fpul ! encoding: [0x56,0x48]
! BE:    encoding: [0x48,0x56]
	lds.l	@r8+,fpul
! CHECK: lds.l @r15+,fpul ! encoding: [0x56,0x4f]
! BE:    encoding: [0x4f,0x56]
	lds.l	@r15+,fpul
! CHECK: lds r0,fpul ! encoding: [0x5a,0x40]
! BE:    encoding: [0x40,0x5a]
	lds	r0,fpul
! CHECK: lds r8,fpul ! encoding: [0x5a,0x48]
! BE:    encoding: [0x48,0x5a]
	lds	r8,fpul
! CHECK: lds r15,fpul ! encoding: [0x5a,0x4f]
! BE:    encoding: [0x4f,0x5a]
	lds	r15,fpul
! CHECK: sts.l fpscr,@-r0 ! encoding: [0x62,0x40]
! BE:    encoding: [0x40,0x62]
	sts.l	fpscr,@-r0
! CHECK: sts.l fpscr,@-r8 ! encoding: [0x62,0x48]
! BE:    encoding: [0x48,0x62]
	sts.l	fpscr,@-r8
! CHECK: sts.l fpscr,@-r15 ! encoding: [0x62,0x4f]
! BE:    encoding: [0x4f,0x62]
	sts.l	fpscr,@-r15
! CHECK: lds.l @r0+,fpscr ! encoding: [0x66,0x40]
! BE:    encoding: [0x40,0x66]
	lds.l	@r0+,fpscr
! CHECK: lds.l @r8+,fpscr ! encoding: [0x66,0x48]
! BE:    encoding: [0x48,0x66]
	lds.l	@r8+,fpscr
! CHECK: lds.l @r15+,fpscr ! encoding: [0x66,0x4f]
! BE:    encoding: [0x4f,0x66]
	lds.l	@r15+,fpscr
! CHECK: lds r0,fpscr ! encoding: [0x6a,0x40]
! BE:    encoding: [0x40,0x6a]
	lds	r0,fpscr
! CHECK: lds r8,fpscr ! encoding: [0x6a,0x48]
! BE:    encoding: [0x48,0x6a]
	lds	r8,fpscr
! CHECK: lds r15,fpscr ! encoding: [0x6a,0x4f]
! BE:    encoding: [0x4f,0x6a]
	lds	r15,fpscr
! CHECK: stc.l r0_bank,@-r0 ! encoding: [0x83,0x40]
! BE:    encoding: [0x40,0x83]
	stc.l	r0_bank,@-r0
! CHECK: stc.l r0_bank,@-r8 ! encoding: [0x83,0x48]
! BE:    encoding: [0x48,0x83]
	stc.l	r0_bank,@-r8
! CHECK: stc.l r7_bank,@-r15 ! encoding: [0xf3,0x4f]
! BE:    encoding: [0x4f,0xf3]
	stc.l	r7_bank,@-r15
! CHECK: ldc.l @r0+,r0_bank ! encoding: [0x87,0x40]
! BE:    encoding: [0x40,0x87]
	ldc.l	@r0+,r0_bank
! CHECK: ldc.l @r8+,r0_bank ! encoding: [0x87,0x48]
! BE:    encoding: [0x48,0x87]
	ldc.l	@r8+,r0_bank
! CHECK: ldc.l @r15+,r7_bank ! encoding: [0xf7,0x4f]
! BE:    encoding: [0x4f,0xf7]
	ldc.l	@r15+,r7_bank
! CHECK: ldc r0,r0_bank ! encoding: [0x8e,0x40]
! BE:    encoding: [0x40,0x8e]
	ldc	r0,r0_bank
! CHECK: ldc r8,r0_bank ! encoding: [0x8e,0x48]
! BE:    encoding: [0x48,0x8e]
	ldc	r8,r0_bank
! CHECK: ldc r15,r7_bank ! encoding: [0xfe,0x4f]
! BE:    encoding: [0x4f,0xfe]
	ldc	r15,r7_bank
! CHECK: movua.l @r0,r0 ! encoding: [0xa9,0x40]
! BE:    encoding: [0x40,0xa9]
	movua.l	@r0,r0
! CHECK: movua.l @r8,r0 ! encoding: [0xa9,0x48]
! BE:    encoding: [0x48,0xa9]
	movua.l	@r8,r0
! CHECK: movua.l @r15,r0 ! encoding: [0xa9,0x4f]
! BE:    encoding: [0x4f,0xa9]
	movua.l	@r15,r0
! CHECK: movua.l @r0+,r0 ! encoding: [0xe9,0x40]
! BE:    encoding: [0x40,0xe9]
	movua.l	@r0+,r0
! CHECK: movua.l @r8+,r0 ! encoding: [0xe9,0x48]
! BE:    encoding: [0x48,0xe9]
	movua.l	@r8+,r0
! CHECK: movua.l @r15+,r0 ! encoding: [0xe9,0x4f]
! BE:    encoding: [0x4f,0xe9]
	movua.l	@r15+,r0
! CHECK: stc.l dbr,@-r0 ! encoding: [0xf2,0x40]
! BE:    encoding: [0x40,0xf2]
	stc.l	dbr,@-r0
! CHECK: stc.l dbr,@-r8 ! encoding: [0xf2,0x48]
! BE:    encoding: [0x48,0xf2]
	stc.l	dbr,@-r8
! CHECK: stc.l dbr,@-r15 ! encoding: [0xf2,0x4f]
! BE:    encoding: [0x4f,0xf2]
	stc.l	dbr,@-r15
! CHECK: ldc.l @r0+,dbr ! encoding: [0xf6,0x40]
! BE:    encoding: [0x40,0xf6]
	ldc.l	@r0+,dbr
! CHECK: ldc.l @r8+,dbr ! encoding: [0xf6,0x48]
! BE:    encoding: [0x48,0xf6]
	ldc.l	@r8+,dbr
! CHECK: ldc.l @r15+,dbr ! encoding: [0xf6,0x4f]
! BE:    encoding: [0x4f,0xf6]
	ldc.l	@r15+,dbr
! CHECK: ldc r0,dbr ! encoding: [0xfa,0x40]
! BE:    encoding: [0x40,0xfa]
	ldc	r0,dbr
! CHECK: ldc r8,dbr ! encoding: [0xfa,0x48]
! BE:    encoding: [0x48,0xfa]
	ldc	r8,dbr
! CHECK: ldc r15,dbr ! encoding: [0xfa,0x4f]
! BE:    encoding: [0x4f,0xfa]
	ldc	r15,dbr
! CHECK: mov.l @(0,r0),r0 ! encoding: [0x00,0x50]
! BE:    encoding: [0x50,0x00]
	mov.l	@(0,r0),r0
! CHECK: mov.l @(0,r0),r8 ! encoding: [0x00,0x58]
! BE:    encoding: [0x58,0x00]
	mov.l	@(0,r0),r8
! CHECK: mov.l @(60,r15),r15 ! encoding: [0xff,0x5f]
! BE:    encoding: [0x5f,0xff]
	mov.l	@(60,r15),r15
! CHECK: mov.b @r0,r0 ! encoding: [0x00,0x60]
! BE:    encoding: [0x60,0x00]
	mov.b	@r0,r0
! CHECK: mov.b @r0,r8 ! encoding: [0x00,0x68]
! BE:    encoding: [0x68,0x00]
	mov.b	@r0,r8
! CHECK: mov.b @r15,r15 ! encoding: [0xf0,0x6f]
! BE:    encoding: [0x6f,0xf0]
	mov.b	@r15,r15
! CHECK: mov.w @r0,r0 ! encoding: [0x01,0x60]
! BE:    encoding: [0x60,0x01]
	mov.w	@r0,r0
! CHECK: mov.w @r0,r8 ! encoding: [0x01,0x68]
! BE:    encoding: [0x68,0x01]
	mov.w	@r0,r8
! CHECK: mov.w @r15,r15 ! encoding: [0xf1,0x6f]
! BE:    encoding: [0x6f,0xf1]
	mov.w	@r15,r15
! CHECK: mov.l @r0,r0 ! encoding: [0x02,0x60]
! BE:    encoding: [0x60,0x02]
	mov.l	@r0,r0
! CHECK: mov.l @r0,r8 ! encoding: [0x02,0x68]
! BE:    encoding: [0x68,0x02]
	mov.l	@r0,r8
! CHECK: mov.l @r15,r15 ! encoding: [0xf2,0x6f]
! BE:    encoding: [0x6f,0xf2]
	mov.l	@r15,r15
! CHECK: mov r0,r0 ! encoding: [0x03,0x60]
! BE:    encoding: [0x60,0x03]
	mov	r0,r0
! CHECK: mov r0,r8 ! encoding: [0x03,0x68]
! BE:    encoding: [0x68,0x03]
	mov	r0,r8
! CHECK: mov r15,r15 ! encoding: [0xf3,0x6f]
! BE:    encoding: [0x6f,0xf3]
	mov	r15,r15
! CHECK: mov.b @r0+,r0 ! encoding: [0x04,0x60]
! BE:    encoding: [0x60,0x04]
	mov.b	@r0+,r0
! CHECK: mov.b @r0+,r8 ! encoding: [0x04,0x68]
! BE:    encoding: [0x68,0x04]
	mov.b	@r0+,r8
! CHECK: mov.b @r15+,r15 ! encoding: [0xf4,0x6f]
! BE:    encoding: [0x6f,0xf4]
	mov.b	@r15+,r15
! CHECK: mov.w @r0+,r0 ! encoding: [0x05,0x60]
! BE:    encoding: [0x60,0x05]
	mov.w	@r0+,r0
! CHECK: mov.w @r0+,r8 ! encoding: [0x05,0x68]
! BE:    encoding: [0x68,0x05]
	mov.w	@r0+,r8
! CHECK: mov.w @r15+,r15 ! encoding: [0xf5,0x6f]
! BE:    encoding: [0x6f,0xf5]
	mov.w	@r15+,r15
! CHECK: mov.l @r0+,r0 ! encoding: [0x06,0x60]
! BE:    encoding: [0x60,0x06]
	mov.l	@r0+,r0
! CHECK: mov.l @r0+,r8 ! encoding: [0x06,0x68]
! BE:    encoding: [0x68,0x06]
	mov.l	@r0+,r8
! CHECK: mov.l @r15+,r15 ! encoding: [0xf6,0x6f]
! BE:    encoding: [0x6f,0xf6]
	mov.l	@r15+,r15
! CHECK: not r0,r0 ! encoding: [0x07,0x60]
! BE:    encoding: [0x60,0x07]
	not	r0,r0
! CHECK: not r0,r8 ! encoding: [0x07,0x68]
! BE:    encoding: [0x68,0x07]
	not	r0,r8
! CHECK: not r15,r15 ! encoding: [0xf7,0x6f]
! BE:    encoding: [0x6f,0xf7]
	not	r15,r15
! CHECK: swap.b r0,r0 ! encoding: [0x08,0x60]
! BE:    encoding: [0x60,0x08]
	swap.b	r0,r0
! CHECK: swap.b r0,r8 ! encoding: [0x08,0x68]
! BE:    encoding: [0x68,0x08]
	swap.b	r0,r8
! CHECK: swap.b r15,r15 ! encoding: [0xf8,0x6f]
! BE:    encoding: [0x6f,0xf8]
	swap.b	r15,r15
! CHECK: swap.w r0,r0 ! encoding: [0x09,0x60]
! BE:    encoding: [0x60,0x09]
	swap.w	r0,r0
! CHECK: swap.w r0,r8 ! encoding: [0x09,0x68]
! BE:    encoding: [0x68,0x09]
	swap.w	r0,r8
! CHECK: swap.w r15,r15 ! encoding: [0xf9,0x6f]
! BE:    encoding: [0x6f,0xf9]
	swap.w	r15,r15
! CHECK: negc r0,r0 ! encoding: [0x0a,0x60]
! BE:    encoding: [0x60,0x0a]
	negc	r0,r0
! CHECK: negc r0,r8 ! encoding: [0x0a,0x68]
! BE:    encoding: [0x68,0x0a]
	negc	r0,r8
! CHECK: negc r15,r15 ! encoding: [0xfa,0x6f]
! BE:    encoding: [0x6f,0xfa]
	negc	r15,r15
! CHECK: neg r0,r0 ! encoding: [0x0b,0x60]
! BE:    encoding: [0x60,0x0b]
	neg	r0,r0
! CHECK: neg r0,r8 ! encoding: [0x0b,0x68]
! BE:    encoding: [0x68,0x0b]
	neg	r0,r8
! CHECK: neg r15,r15 ! encoding: [0xfb,0x6f]
! BE:    encoding: [0x6f,0xfb]
	neg	r15,r15
! CHECK: extu.b r0,r0 ! encoding: [0x0c,0x60]
! BE:    encoding: [0x60,0x0c]
	extu.b	r0,r0
! CHECK: extu.b r0,r8 ! encoding: [0x0c,0x68]
! BE:    encoding: [0x68,0x0c]
	extu.b	r0,r8
! CHECK: extu.b r15,r15 ! encoding: [0xfc,0x6f]
! BE:    encoding: [0x6f,0xfc]
	extu.b	r15,r15
! CHECK: extu.w r0,r0 ! encoding: [0x0d,0x60]
! BE:    encoding: [0x60,0x0d]
	extu.w	r0,r0
! CHECK: extu.w r0,r8 ! encoding: [0x0d,0x68]
! BE:    encoding: [0x68,0x0d]
	extu.w	r0,r8
! CHECK: extu.w r15,r15 ! encoding: [0xfd,0x6f]
! BE:    encoding: [0x6f,0xfd]
	extu.w	r15,r15
! CHECK: exts.b r0,r0 ! encoding: [0x0e,0x60]
! BE:    encoding: [0x60,0x0e]
	exts.b	r0,r0
! CHECK: exts.b r0,r8 ! encoding: [0x0e,0x68]
! BE:    encoding: [0x68,0x0e]
	exts.b	r0,r8
! CHECK: exts.b r15,r15 ! encoding: [0xfe,0x6f]
! BE:    encoding: [0x6f,0xfe]
	exts.b	r15,r15
! CHECK: exts.w r0,r0 ! encoding: [0x0f,0x60]
! BE:    encoding: [0x60,0x0f]
	exts.w	r0,r0
! CHECK: exts.w r0,r8 ! encoding: [0x0f,0x68]
! BE:    encoding: [0x68,0x0f]
	exts.w	r0,r8
! CHECK: exts.w r15,r15 ! encoding: [0xff,0x6f]
! BE:    encoding: [0x6f,0xff]
	exts.w	r15,r15
! CHECK: add #0,r0 ! encoding: [0x00,0x70]
! BE:    encoding: [0x70,0x00]
	add	#0,r0
! CHECK: add #0,r8 ! encoding: [0x00,0x78]
! BE:    encoding: [0x78,0x00]
	add	#0,r8
! CHECK: add #-1,r15 ! encoding: [0xff,0x7f]
! BE:    encoding: [0x7f,0xff]
	add	#-1,r15
! CHECK: mov.b r0,@(0,r0) ! encoding: [0x00,0x80]
! BE:    encoding: [0x80,0x00]
	mov.b	r0,@(0,r0)
! CHECK: mov.b r0,@(0,r8) ! encoding: [0x80,0x80]
! BE:    encoding: [0x80,0x80]
	mov.b	r0,@(0,r8)
! CHECK: mov.b r0,@(15,r15) ! encoding: [0xff,0x80]
! BE:    encoding: [0x80,0xff]
	mov.b	r0,@(15,r15)
! CHECK: mov.w r0,@(0,r0) ! encoding: [0x00,0x81]
! BE:    encoding: [0x81,0x00]
	mov.w	r0,@(0,r0)
! CHECK: mov.w r0,@(0,r8) ! encoding: [0x80,0x81]
! BE:    encoding: [0x81,0x80]
	mov.w	r0,@(0,r8)
! CHECK: mov.w r0,@(30,r15) ! encoding: [0xff,0x81]
! BE:    encoding: [0x81,0xff]
	mov.w	r0,@(30,r15)
! CHECK: mov.b @(0,r0),r0 ! encoding: [0x00,0x84]
! BE:    encoding: [0x84,0x00]
	mov.b	@(0,r0),r0
! CHECK: mov.b @(0,r8),r0 ! encoding: [0x80,0x84]
! BE:    encoding: [0x84,0x80]
	mov.b	@(0,r8),r0
! CHECK: mov.b @(15,r15),r0 ! encoding: [0xff,0x84]
! BE:    encoding: [0x84,0xff]
	mov.b	@(15,r15),r0
! CHECK: mov.w @(0,r0),r0 ! encoding: [0x00,0x85]
! BE:    encoding: [0x85,0x00]
	mov.w	@(0,r0),r0
! CHECK: mov.w @(0,r8),r0 ! encoding: [0x80,0x85]
! BE:    encoding: [0x85,0x80]
	mov.w	@(0,r8),r0
! CHECK: mov.w @(30,r15),r0 ! encoding: [0xff,0x85]
! BE:    encoding: [0x85,0xff]
	mov.w	@(30,r15),r0
! CHECK: cmp/eq #0,r0 ! encoding: [0x00,0x88]
! BE:    encoding: [0x88,0x00]
	cmp/eq	#0,r0
! CHECK: cmp/eq #-128,r0 ! encoding: [0x80,0x88]
! BE:    encoding: [0x88,0x80]
	cmp/eq	#-128,r0
! CHECK: cmp/eq #-1,r0 ! encoding: [0xff,0x88]
! BE:    encoding: [0x88,0xff]
	cmp/eq	#-1,r0
! CHECK: mov.b r0,@(0,gbr) ! encoding: [0x00,0xc0]
! BE:    encoding: [0xc0,0x00]
	mov.b	r0,@(0,gbr)
! CHECK: mov.b r0,@(128,gbr) ! encoding: [0x80,0xc0]
! BE:    encoding: [0xc0,0x80]
	mov.b	r0,@(128,gbr)
! CHECK: mov.b r0,@(255,gbr) ! encoding: [0xff,0xc0]
! BE:    encoding: [0xc0,0xff]
	mov.b	r0,@(255,gbr)
! CHECK: mov.w r0,@(0,gbr) ! encoding: [0x00,0xc1]
! BE:    encoding: [0xc1,0x00]
	mov.w	r0,@(0,gbr)
! CHECK: mov.w r0,@(256,gbr) ! encoding: [0x80,0xc1]
! BE:    encoding: [0xc1,0x80]
	mov.w	r0,@(256,gbr)
! CHECK: mov.w r0,@(510,gbr) ! encoding: [0xff,0xc1]
! BE:    encoding: [0xc1,0xff]
	mov.w	r0,@(510,gbr)
! CHECK: mov.l r0,@(0,gbr) ! encoding: [0x00,0xc2]
! BE:    encoding: [0xc2,0x00]
	mov.l	r0,@(0,gbr)
! CHECK: mov.l r0,@(512,gbr) ! encoding: [0x80,0xc2]
! BE:    encoding: [0xc2,0x80]
	mov.l	r0,@(512,gbr)
! CHECK: mov.l r0,@(1020,gbr) ! encoding: [0xff,0xc2]
! BE:    encoding: [0xc2,0xff]
	mov.l	r0,@(1020,gbr)
! CHECK: trapa #0 ! encoding: [0x00,0xc3]
! BE:    encoding: [0xc3,0x00]
	trapa	#0
! CHECK: trapa #128 ! encoding: [0x80,0xc3]
! BE:    encoding: [0xc3,0x80]
	trapa	#128
! CHECK: trapa #255 ! encoding: [0xff,0xc3]
! BE:    encoding: [0xc3,0xff]
	trapa	#255
! CHECK: mov.b @(0,gbr),r0 ! encoding: [0x00,0xc4]
! BE:    encoding: [0xc4,0x00]
	mov.b	@(0,gbr),r0
! CHECK: mov.b @(128,gbr),r0 ! encoding: [0x80,0xc4]
! BE:    encoding: [0xc4,0x80]
	mov.b	@(128,gbr),r0
! CHECK: mov.b @(255,gbr),r0 ! encoding: [0xff,0xc4]
! BE:    encoding: [0xc4,0xff]
	mov.b	@(255,gbr),r0
! CHECK: mov.w @(0,gbr),r0 ! encoding: [0x00,0xc5]
! BE:    encoding: [0xc5,0x00]
	mov.w	@(0,gbr),r0
! CHECK: mov.w @(256,gbr),r0 ! encoding: [0x80,0xc5]
! BE:    encoding: [0xc5,0x80]
	mov.w	@(256,gbr),r0
! CHECK: mov.w @(510,gbr),r0 ! encoding: [0xff,0xc5]
! BE:    encoding: [0xc5,0xff]
	mov.w	@(510,gbr),r0
! CHECK: mov.l @(0,gbr),r0 ! encoding: [0x00,0xc6]
! BE:    encoding: [0xc6,0x00]
	mov.l	@(0,gbr),r0
! CHECK: mov.l @(512,gbr),r0 ! encoding: [0x80,0xc6]
! BE:    encoding: [0xc6,0x80]
	mov.l	@(512,gbr),r0
! CHECK: mov.l @(1020,gbr),r0 ! encoding: [0xff,0xc6]
! BE:    encoding: [0xc6,0xff]
	mov.l	@(1020,gbr),r0
! CHECK: tst #0,r0 ! encoding: [0x00,0xc8]
! BE:    encoding: [0xc8,0x00]
	tst	#0,r0
! CHECK: tst #128,r0 ! encoding: [0x80,0xc8]
! BE:    encoding: [0xc8,0x80]
	tst	#128,r0
! CHECK: tst #255,r0 ! encoding: [0xff,0xc8]
! BE:    encoding: [0xc8,0xff]
	tst	#255,r0
! CHECK: and #0,r0 ! encoding: [0x00,0xc9]
! BE:    encoding: [0xc9,0x00]
	and	#0,r0
! CHECK: and #128,r0 ! encoding: [0x80,0xc9]
! BE:    encoding: [0xc9,0x80]
	and	#128,r0
! CHECK: and #255,r0 ! encoding: [0xff,0xc9]
! BE:    encoding: [0xc9,0xff]
	and	#255,r0
! CHECK: xor #0,r0 ! encoding: [0x00,0xca]
! BE:    encoding: [0xca,0x00]
	xor	#0,r0
! CHECK: xor #128,r0 ! encoding: [0x80,0xca]
! BE:    encoding: [0xca,0x80]
	xor	#128,r0
! CHECK: xor #255,r0 ! encoding: [0xff,0xca]
! BE:    encoding: [0xca,0xff]
	xor	#255,r0
! CHECK: or #0,r0 ! encoding: [0x00,0xcb]
! BE:    encoding: [0xcb,0x00]
	or	#0,r0
! CHECK: or #128,r0 ! encoding: [0x80,0xcb]
! BE:    encoding: [0xcb,0x80]
	or	#128,r0
! CHECK: or #255,r0 ! encoding: [0xff,0xcb]
! BE:    encoding: [0xcb,0xff]
	or	#255,r0
! CHECK: tst.b #0,@(r0,gbr) ! encoding: [0x00,0xcc]
! BE:    encoding: [0xcc,0x00]
	tst.b	#0,@(r0,gbr)
! CHECK: tst.b #128,@(r0,gbr) ! encoding: [0x80,0xcc]
! BE:    encoding: [0xcc,0x80]
	tst.b	#128,@(r0,gbr)
! CHECK: tst.b #255,@(r0,gbr) ! encoding: [0xff,0xcc]
! BE:    encoding: [0xcc,0xff]
	tst.b	#255,@(r0,gbr)
! CHECK: and.b #0,@(r0,gbr) ! encoding: [0x00,0xcd]
! BE:    encoding: [0xcd,0x00]
	and.b	#0,@(r0,gbr)
! CHECK: and.b #128,@(r0,gbr) ! encoding: [0x80,0xcd]
! BE:    encoding: [0xcd,0x80]
	and.b	#128,@(r0,gbr)
! CHECK: and.b #255,@(r0,gbr) ! encoding: [0xff,0xcd]
! BE:    encoding: [0xcd,0xff]
	and.b	#255,@(r0,gbr)
! CHECK: xor.b #0,@(r0,gbr) ! encoding: [0x00,0xce]
! BE:    encoding: [0xce,0x00]
	xor.b	#0,@(r0,gbr)
! CHECK: xor.b #128,@(r0,gbr) ! encoding: [0x80,0xce]
! BE:    encoding: [0xce,0x80]
	xor.b	#128,@(r0,gbr)
! CHECK: xor.b #255,@(r0,gbr) ! encoding: [0xff,0xce]
! BE:    encoding: [0xce,0xff]
	xor.b	#255,@(r0,gbr)
! CHECK: or.b #0,@(r0,gbr) ! encoding: [0x00,0xcf]
! BE:    encoding: [0xcf,0x00]
	or.b	#0,@(r0,gbr)
! CHECK: or.b #128,@(r0,gbr) ! encoding: [0x80,0xcf]
! BE:    encoding: [0xcf,0x80]
	or.b	#128,@(r0,gbr)
! CHECK: or.b #255,@(r0,gbr) ! encoding: [0xff,0xcf]
! BE:    encoding: [0xcf,0xff]
	or.b	#255,@(r0,gbr)
! CHECK: mov #0,r0 ! encoding: [0x00,0xe0]
! BE:    encoding: [0xe0,0x00]
	mov	#0,r0
! CHECK: mov #0,r8 ! encoding: [0x00,0xe8]
! BE:    encoding: [0xe8,0x00]
	mov	#0,r8
! CHECK: mov #-1,r15 ! encoding: [0xff,0xef]
! BE:    encoding: [0xef,0xff]
	mov	#-1,r15
! CHECK: fadd fr0,fr0 ! encoding: [0x00,0xf0]
! BE:    encoding: [0xf0,0x00]
	fadd	fr0,fr0
! CHECK: fadd fr0,fr8 ! encoding: [0x00,0xf8]
! BE:    encoding: [0xf8,0x00]
	fadd	fr0,fr8
! CHECK: fadd fr15,fr15 ! encoding: [0xf0,0xff]
! BE:    encoding: [0xff,0xf0]
	fadd	fr15,fr15
! CHECK: fsub fr0,fr0 ! encoding: [0x01,0xf0]
! BE:    encoding: [0xf0,0x01]
	fsub	fr0,fr0
! CHECK: fsub fr0,fr8 ! encoding: [0x01,0xf8]
! BE:    encoding: [0xf8,0x01]
	fsub	fr0,fr8
! CHECK: fsub fr15,fr15 ! encoding: [0xf1,0xff]
! BE:    encoding: [0xff,0xf1]
	fsub	fr15,fr15
! CHECK: fmul fr0,fr0 ! encoding: [0x02,0xf0]
! BE:    encoding: [0xf0,0x02]
	fmul	fr0,fr0
! CHECK: fmul fr0,fr8 ! encoding: [0x02,0xf8]
! BE:    encoding: [0xf8,0x02]
	fmul	fr0,fr8
! CHECK: fmul fr15,fr15 ! encoding: [0xf2,0xff]
! BE:    encoding: [0xff,0xf2]
	fmul	fr15,fr15
! CHECK: fdiv fr0,fr0 ! encoding: [0x03,0xf0]
! BE:    encoding: [0xf0,0x03]
	fdiv	fr0,fr0
! CHECK: fdiv fr0,fr8 ! encoding: [0x03,0xf8]
! BE:    encoding: [0xf8,0x03]
	fdiv	fr0,fr8
! CHECK: fdiv fr15,fr15 ! encoding: [0xf3,0xff]
! BE:    encoding: [0xff,0xf3]
	fdiv	fr15,fr15
! CHECK: fcmp/eq fr0,fr0 ! encoding: [0x04,0xf0]
! BE:    encoding: [0xf0,0x04]
	fcmp/eq	fr0,fr0
! CHECK: fcmp/eq fr0,fr8 ! encoding: [0x04,0xf8]
! BE:    encoding: [0xf8,0x04]
	fcmp/eq	fr0,fr8
! CHECK: fcmp/eq fr15,fr15 ! encoding: [0xf4,0xff]
! BE:    encoding: [0xff,0xf4]
	fcmp/eq	fr15,fr15
! CHECK: fcmp/gt fr0,fr0 ! encoding: [0x05,0xf0]
! BE:    encoding: [0xf0,0x05]
	fcmp/gt	fr0,fr0
! CHECK: fcmp/gt fr0,fr8 ! encoding: [0x05,0xf8]
! BE:    encoding: [0xf8,0x05]
	fcmp/gt	fr0,fr8
! CHECK: fcmp/gt fr15,fr15 ! encoding: [0xf5,0xff]
! BE:    encoding: [0xff,0xf5]
	fcmp/gt	fr15,fr15
! CHECK: fmov @(r0,r0),fr0 ! encoding: [0x06,0xf0]
! BE:    encoding: [0xf0,0x06]
	fmov	@(r0,r0),fr0
! CHECK: fmov @(r0,r0),fr8 ! encoding: [0x06,0xf8]
! BE:    encoding: [0xf8,0x06]
	fmov	@(r0,r0),fr8
! CHECK: fmov @(r0,r15),fr15 ! encoding: [0xf6,0xff]
! BE:    encoding: [0xff,0xf6]
	fmov	@(r0,r15),fr15
! CHECK: fmov fr0,@(r0,r0) ! encoding: [0x07,0xf0]
! BE:    encoding: [0xf0,0x07]
	fmov	fr0,@(r0,r0)
! CHECK: fmov fr0,@(r0,r8) ! encoding: [0x07,0xf8]
! BE:    encoding: [0xf8,0x07]
	fmov	fr0,@(r0,r8)
! CHECK: fmov fr15,@(r0,r15) ! encoding: [0xf7,0xff]
! BE:    encoding: [0xff,0xf7]
	fmov	fr15,@(r0,r15)
! CHECK: fmov @r0,fr0 ! encoding: [0x08,0xf0]
! BE:    encoding: [0xf0,0x08]
	fmov	@r0,fr0
! CHECK: fmov @r0,fr8 ! encoding: [0x08,0xf8]
! BE:    encoding: [0xf8,0x08]
	fmov	@r0,fr8
! CHECK: fmov @r15,fr15 ! encoding: [0xf8,0xff]
! BE:    encoding: [0xff,0xf8]
	fmov	@r15,fr15
! CHECK: fmov @r0+,fr0 ! encoding: [0x09,0xf0]
! BE:    encoding: [0xf0,0x09]
	fmov	@r0+,fr0
! CHECK: fmov @r0+,fr8 ! encoding: [0x09,0xf8]
! BE:    encoding: [0xf8,0x09]
	fmov	@r0+,fr8
! CHECK: fmov @r15+,fr15 ! encoding: [0xf9,0xff]
! BE:    encoding: [0xff,0xf9]
	fmov	@r15+,fr15
! CHECK: fmov fr0,@r0 ! encoding: [0x0a,0xf0]
! BE:    encoding: [0xf0,0x0a]
	fmov	fr0,@r0
! CHECK: fmov fr0,@r8 ! encoding: [0x0a,0xf8]
! BE:    encoding: [0xf8,0x0a]
	fmov	fr0,@r8
! CHECK: fmov fr15,@r15 ! encoding: [0xfa,0xff]
! BE:    encoding: [0xff,0xfa]
	fmov	fr15,@r15
! CHECK: fmov fr0,@-r0 ! encoding: [0x0b,0xf0]
! BE:    encoding: [0xf0,0x0b]
	fmov	fr0,@-r0
! CHECK: fmov fr0,@-r8 ! encoding: [0x0b,0xf8]
! BE:    encoding: [0xf8,0x0b]
	fmov	fr0,@-r8
! CHECK: fmov fr15,@-r15 ! encoding: [0xfb,0xff]
! BE:    encoding: [0xff,0xfb]
	fmov	fr15,@-r15
! CHECK: fmov fr0,fr0 ! encoding: [0x0c,0xf0]
! BE:    encoding: [0xf0,0x0c]
	fmov	fr0,fr0
! CHECK: fmov fr0,fr8 ! encoding: [0x0c,0xf8]
! BE:    encoding: [0xf8,0x0c]
	fmov	fr0,fr8
! CHECK: fmov fr15,fr15 ! encoding: [0xfc,0xff]
! BE:    encoding: [0xff,0xfc]
	fmov	fr15,fr15
! CHECK: fsts fpul,fr0 ! encoding: [0x0d,0xf0]
! BE:    encoding: [0xf0,0x0d]
	fsts	fpul,fr0
! CHECK: fsts fpul,fr8 ! encoding: [0x0d,0xf8]
! BE:    encoding: [0xf8,0x0d]
	fsts	fpul,fr8
! CHECK: fsts fpul,fr15 ! encoding: [0x0d,0xff]
! BE:    encoding: [0xff,0x0d]
	fsts	fpul,fr15
! CHECK: fmac fr0,fr0,fr0 ! encoding: [0x0e,0xf0]
! BE:    encoding: [0xf0,0x0e]
	fmac	fr0,fr0,fr0
! CHECK: fmac fr0,fr0,fr8 ! encoding: [0x0e,0xf8]
! BE:    encoding: [0xf8,0x0e]
	fmac	fr0,fr0,fr8
! CHECK: fmac fr0,fr15,fr15 ! encoding: [0xfe,0xff]
! BE:    encoding: [0xff,0xfe]
	fmac	fr0,fr15,fr15
! CHECK: flds fr0,fpul ! encoding: [0x1d,0xf0]
! BE:    encoding: [0xf0,0x1d]
	flds	fr0,fpul
! CHECK: flds fr8,fpul ! encoding: [0x1d,0xf8]
! BE:    encoding: [0xf8,0x1d]
	flds	fr8,fpul
! CHECK: flds fr15,fpul ! encoding: [0x1d,0xff]
! BE:    encoding: [0xff,0x1d]
	flds	fr15,fpul
! CHECK: float fpul,fr0 ! encoding: [0x2d,0xf0]
! BE:    encoding: [0xf0,0x2d]
	float	fpul,fr0
! CHECK: float fpul,fr8 ! encoding: [0x2d,0xf8]
! BE:    encoding: [0xf8,0x2d]
	float	fpul,fr8
! CHECK: float fpul,fr15 ! encoding: [0x2d,0xff]
! BE:    encoding: [0xff,0x2d]
	float	fpul,fr15
! CHECK: ftrc fr0,fpul ! encoding: [0x3d,0xf0]
! BE:    encoding: [0xf0,0x3d]
	ftrc	fr0,fpul
! CHECK: ftrc fr8,fpul ! encoding: [0x3d,0xf8]
! BE:    encoding: [0xf8,0x3d]
	ftrc	fr8,fpul
! CHECK: ftrc fr15,fpul ! encoding: [0x3d,0xff]
! BE:    encoding: [0xff,0x3d]
	ftrc	fr15,fpul
! CHECK: fneg fr0 ! encoding: [0x4d,0xf0]
! BE:    encoding: [0xf0,0x4d]
	fneg	fr0
! CHECK: fneg fr8 ! encoding: [0x4d,0xf8]
! BE:    encoding: [0xf8,0x4d]
	fneg	fr8
! CHECK: fneg fr15 ! encoding: [0x4d,0xff]
! BE:    encoding: [0xff,0x4d]
	fneg	fr15
! CHECK: fabs fr0 ! encoding: [0x5d,0xf0]
! BE:    encoding: [0xf0,0x5d]
	fabs	fr0
! CHECK: fabs fr8 ! encoding: [0x5d,0xf8]
! BE:    encoding: [0xf8,0x5d]
	fabs	fr8
! CHECK: fabs fr15 ! encoding: [0x5d,0xff]
! BE:    encoding: [0xff,0x5d]
	fabs	fr15
! CHECK: fsqrt fr0 ! encoding: [0x6d,0xf0]
! BE:    encoding: [0xf0,0x6d]
	fsqrt	fr0
! CHECK: fsqrt fr8 ! encoding: [0x6d,0xf8]
! BE:    encoding: [0xf8,0x6d]
	fsqrt	fr8
! CHECK: fsqrt fr15 ! encoding: [0x6d,0xff]
! BE:    encoding: [0xff,0x6d]
	fsqrt	fr15
! CHECK: fsrra fr0 ! encoding: [0x7d,0xf0]
! BE:    encoding: [0xf0,0x7d]
	fsrra	fr0
! CHECK: fsrra fr8 ! encoding: [0x7d,0xf8]
! BE:    encoding: [0xf8,0x7d]
	fsrra	fr8
! CHECK: fsrra fr15 ! encoding: [0x7d,0xff]
! BE:    encoding: [0xff,0x7d]
	fsrra	fr15
! CHECK: fldi0 fr0 ! encoding: [0x8d,0xf0]
! BE:    encoding: [0xf0,0x8d]
	fldi0	fr0
! CHECK: fldi0 fr8 ! encoding: [0x8d,0xf8]
! BE:    encoding: [0xf8,0x8d]
	fldi0	fr8
! CHECK: fldi0 fr15 ! encoding: [0x8d,0xff]
! BE:    encoding: [0xff,0x8d]
	fldi0	fr15
! CHECK: fldi1 fr0 ! encoding: [0x9d,0xf0]
! BE:    encoding: [0xf0,0x9d]
	fldi1	fr0
! CHECK: fldi1 fr8 ! encoding: [0x9d,0xf8]
! BE:    encoding: [0xf8,0x9d]
	fldi1	fr8
! CHECK: fldi1 fr15 ! encoding: [0x9d,0xff]
! BE:    encoding: [0xff,0x9d]
	fldi1	fr15
! CHECK: fcnvsd fpul,dr0 ! encoding: [0xad,0xf0]
! BE:    encoding: [0xf0,0xad]
	fcnvsd	fpul,dr0
! CHECK: fcnvsd fpul,dr8 ! encoding: [0xad,0xf8]
! BE:    encoding: [0xf8,0xad]
	fcnvsd	fpul,dr8
! CHECK: fcnvsd fpul,dr14 ! encoding: [0xad,0xfe]
! BE:    encoding: [0xfe,0xad]
	fcnvsd	fpul,dr14
! CHECK: fcnvds dr0,fpul ! encoding: [0xbd,0xf0]
! BE:    encoding: [0xf0,0xbd]
	fcnvds	dr0,fpul
! CHECK: fcnvds dr8,fpul ! encoding: [0xbd,0xf8]
! BE:    encoding: [0xf8,0xbd]
	fcnvds	dr8,fpul
! CHECK: fcnvds dr14,fpul ! encoding: [0xbd,0xfe]
! BE:    encoding: [0xfe,0xbd]
	fcnvds	dr14,fpul
! CHECK: fipr fv0,fv0 ! encoding: [0xed,0xf0]
! BE:    encoding: [0xf0,0xed]
	fipr	fv0,fv0
! CHECK: fipr fv0,fv8 ! encoding: [0xed,0xf8]
! BE:    encoding: [0xf8,0xed]
	fipr	fv0,fv8
! CHECK: fipr fv12,fv12 ! encoding: [0xed,0xff]
! BE:    encoding: [0xff,0xed]
	fipr	fv12,fv12
! CHECK: fsca fpul,dr0 ! encoding: [0xfd,0xf0]
! BE:    encoding: [0xf0,0xfd]
	fsca	fpul,dr0
! CHECK: fsca fpul,dr8 ! encoding: [0xfd,0xf8]
! BE:    encoding: [0xf8,0xfd]
	fsca	fpul,dr8
! CHECK: fsca fpul,dr14 ! encoding: [0xfd,0xfe]
! BE:    encoding: [0xfe,0xfd]
	fsca	fpul,dr14
! CHECK: ftrv xmtrx,fv0 ! encoding: [0xfd,0xf1]
! BE:    encoding: [0xf1,0xfd]
	ftrv	xmtrx,fv0
! CHECK: ftrv xmtrx,fv8 ! encoding: [0xfd,0xf9]
! BE:    encoding: [0xf9,0xfd]
	ftrv	xmtrx,fv8
! CHECK: ftrv xmtrx,fv12 ! encoding: [0xfd,0xfd]
! BE:    encoding: [0xfd,0xfd]
	ftrv	xmtrx,fv12
! CHECK: fschg ! encoding: [0xfd,0xf3]
! BE:    encoding: [0xf3,0xfd]
	fschg
! CHECK: fpchg ! encoding: [0xfd,0xf7]
! BE:    encoding: [0xf7,0xfd]
	fpchg
! CHECK: frchg ! encoding: [0xfd,0xfb]
! BE:    encoding: [0xfb,0xfd]
	frchg
