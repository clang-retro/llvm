! RUN: llvm-mc -triple=sh4el-unknown-elf -mcpu=sh4a -show-encoding %s \
! RUN:   | FileCheck %s

! The double-precision forms and the pair moves of the SH-4 FPU. They have the
! encodings of the single forms; FPSCR.PR and FPSCR.SZ select the form. The
! expected encodings are the GNU as 2.42 encodings.

! CHECK: fmov dr0,dr0 ! encoding: [0x0c,0xf0]
	fmov	dr0,dr0
! CHECK: fmov dr14,dr14 ! encoding: [0xec,0xfe]
	fmov	dr14,dr14
! CHECK: fmov dr0,xd0 ! encoding: [0x0c,0xf1]
	fmov	dr0,xd0
! CHECK: fmov dr14,xd14 ! encoding: [0xec,0xff]
	fmov	dr14,xd14
! CHECK: fmov xd0,dr0 ! encoding: [0x1c,0xf0]
	fmov	xd0,dr0
! CHECK: fmov xd14,dr14 ! encoding: [0xfc,0xfe]
	fmov	xd14,dr14
! CHECK: fmov xd0,xd0 ! encoding: [0x1c,0xf1]
	fmov	xd0,xd0
! CHECK: fmov xd14,xd14 ! encoding: [0xfc,0xff]
	fmov	xd14,xd14
! CHECK: fmov @r0,dr0 ! encoding: [0x08,0xf0]
	fmov	@r0,dr0
! CHECK: fmov @r15,dr14 ! encoding: [0xf8,0xfe]
	fmov	@r15,dr14
! CHECK: fmov @r0+,dr0 ! encoding: [0x09,0xf0]
	fmov	@r0+,dr0
! CHECK: fmov @r15+,dr14 ! encoding: [0xf9,0xfe]
	fmov	@r15+,dr14
! CHECK: fmov @(r0,r0),dr0 ! encoding: [0x06,0xf0]
	fmov	@(r0,r0),dr0
! CHECK: fmov @(r0,r15),dr14 ! encoding: [0xf6,0xfe]
	fmov	@(r0,r15),dr14
! CHECK: fmov dr0,@r0 ! encoding: [0x0a,0xf0]
	fmov	dr0,@r0
! CHECK: fmov dr14,@r15 ! encoding: [0xea,0xff]
	fmov	dr14,@r15
! CHECK: fmov dr0,@-r0 ! encoding: [0x0b,0xf0]
	fmov	dr0,@-r0
! CHECK: fmov dr14,@-r15 ! encoding: [0xeb,0xff]
	fmov	dr14,@-r15
! CHECK: fmov dr0,@(r0,r0) ! encoding: [0x07,0xf0]
	fmov	dr0,@(r0,r0)
! CHECK: fmov dr14,@(r0,r15) ! encoding: [0xe7,0xff]
	fmov	dr14,@(r0,r15)
! CHECK: fmov @r0,dr0 ! encoding: [0x08,0xf0]
	fmov.d	@r0,dr0
! CHECK: fmov @r15,dr14 ! encoding: [0xf8,0xfe]
	fmov.d	@r15,dr14
! CHECK: fmov dr0,@r0 ! encoding: [0x0a,0xf0]
	fmov.d	dr0,@r0
! CHECK: fmov dr14,@r15 ! encoding: [0xea,0xff]
	fmov.d	dr14,@r15
! CHECK: fmov @r0,xd0 ! encoding: [0x08,0xf1]
	fmov	@r0,xd0
! CHECK: fmov @r15,xd14 ! encoding: [0xf8,0xff]
	fmov	@r15,xd14
! CHECK: fmov @r0+,xd0 ! encoding: [0x09,0xf1]
	fmov	@r0+,xd0
! CHECK: fmov @r15+,xd14 ! encoding: [0xf9,0xff]
	fmov	@r15+,xd14
! CHECK: fmov @(r0,r0),xd0 ! encoding: [0x06,0xf1]
	fmov	@(r0,r0),xd0
! CHECK: fmov @(r0,r15),xd14 ! encoding: [0xf6,0xff]
	fmov	@(r0,r15),xd14
! CHECK: fmov xd0,@r0 ! encoding: [0x1a,0xf0]
	fmov	xd0,@r0
! CHECK: fmov xd14,@r15 ! encoding: [0xfa,0xff]
	fmov	xd14,@r15
! CHECK: fmov xd0,@-r0 ! encoding: [0x1b,0xf0]
	fmov	xd0,@-r0
! CHECK: fmov xd14,@-r15 ! encoding: [0xfb,0xff]
	fmov	xd14,@-r15
! CHECK: fmov xd0,@(r0,r0) ! encoding: [0x17,0xf0]
	fmov	xd0,@(r0,r0)
! CHECK: fmov xd14,@(r0,r15) ! encoding: [0xf7,0xff]
	fmov	xd14,@(r0,r15)
! CHECK: fmov @r0,xd0 ! encoding: [0x08,0xf1]
	fmov.d	@r0,xd0
! CHECK: fmov @r15,xd14 ! encoding: [0xf8,0xff]
	fmov.d	@r15,xd14
! CHECK: fmov xd0,@r0 ! encoding: [0x1a,0xf0]
	fmov.d	xd0,@r0
! CHECK: fmov xd14,@r15 ! encoding: [0xfa,0xff]
	fmov.d	xd14,@r15
! CHECK: fadd dr0,dr0 ! encoding: [0x00,0xf0]
	fadd	dr0,dr0
! CHECK: fadd dr14,dr14 ! encoding: [0xe0,0xfe]
	fadd	dr14,dr14
! CHECK: fsub dr0,dr0 ! encoding: [0x01,0xf0]
	fsub	dr0,dr0
! CHECK: fsub dr14,dr14 ! encoding: [0xe1,0xfe]
	fsub	dr14,dr14
! CHECK: fmul dr0,dr0 ! encoding: [0x02,0xf0]
	fmul	dr0,dr0
! CHECK: fmul dr14,dr14 ! encoding: [0xe2,0xfe]
	fmul	dr14,dr14
! CHECK: fdiv dr0,dr0 ! encoding: [0x03,0xf0]
	fdiv	dr0,dr0
! CHECK: fdiv dr14,dr14 ! encoding: [0xe3,0xfe]
	fdiv	dr14,dr14
! CHECK: fcmp/eq dr0,dr0 ! encoding: [0x04,0xf0]
	fcmp/eq	dr0,dr0
! CHECK: fcmp/eq dr14,dr14 ! encoding: [0xe4,0xfe]
	fcmp/eq	dr14,dr14
! CHECK: fcmp/gt dr0,dr0 ! encoding: [0x05,0xf0]
	fcmp/gt	dr0,dr0
! CHECK: fcmp/gt dr14,dr14 ! encoding: [0xe5,0xfe]
	fcmp/gt	dr14,dr14
! CHECK: fabs dr0 ! encoding: [0x5d,0xf0]
	fabs	dr0
! CHECK: fabs dr14 ! encoding: [0x5d,0xfe]
	fabs	dr14
! CHECK: fneg dr0 ! encoding: [0x4d,0xf0]
	fneg	dr0
! CHECK: fneg dr14 ! encoding: [0x4d,0xfe]
	fneg	dr14
! CHECK: fsqrt dr0 ! encoding: [0x6d,0xf0]
	fsqrt	dr0
! CHECK: fsqrt dr14 ! encoding: [0x6d,0xfe]
	fsqrt	dr14
! CHECK: float fpul,dr0 ! encoding: [0x2d,0xf0]
	float	fpul,dr0
! CHECK: float fpul,dr14 ! encoding: [0x2d,0xfe]
	float	fpul,dr14
! CHECK: ftrc dr0,fpul ! encoding: [0x3d,0xf0]
	ftrc	dr0,fpul
! CHECK: ftrc dr14,fpul ! encoding: [0x3d,0xfe]
	ftrc	dr14,fpul
! CHECK: fcnvsd fpul,dr0 ! encoding: [0xad,0xf0]
	fcnvsd	fpul,dr0
! CHECK: fcnvsd fpul,dr14 ! encoding: [0xad,0xfe]
	fcnvsd	fpul,dr14
! CHECK: fcnvds dr0,fpul ! encoding: [0xbd,0xf0]
	fcnvds	dr0,fpul
! CHECK: fcnvds dr14,fpul ! encoding: [0xbd,0xfe]
	fcnvds	dr14,fpul
! CHECK: fsca fpul,dr0 ! encoding: [0xfd,0xf0]
	fsca	fpul,dr0
! CHECK: fsca fpul,dr14 ! encoding: [0xfd,0xfe]
	fsca	fpul,dr14
! CHECK: fmov @r0,fr15 ! encoding: [0x08,0xff]
	fmov.s	@r0,fr15
! CHECK: fmov @r15,fr0 ! encoding: [0xf8,0xf0]
	fmov.s	@r15,fr0
! CHECK: fmov fr0,@-r0 ! encoding: [0x0b,0xf0]
	fmov.s	fr0,@-r0
! CHECK: fmov fr15,@-r15 ! encoding: [0xfb,0xff]
	fmov.s	fr15,@-r15
! CHECK: fsrra fr0 ! encoding: [0x7d,0xf0]
	fsrra	fr0
! CHECK: fsrra fr15 ! encoding: [0x7d,0xff]
	fsrra	fr15
! CHECK: fipr fv0,fv0 ! encoding: [0xed,0xf0]
	fipr	fv0,fv0
! CHECK: fipr fv12,fv12 ! encoding: [0xed,0xff]
	fipr	fv12,fv12
! CHECK: ftrv xmtrx,fv0 ! encoding: [0xfd,0xf1]
	ftrv	xmtrx,fv0
! CHECK: ftrv xmtrx,fv12 ! encoding: [0xfd,0xfd]
	ftrv	xmtrx,fv12
! CHECK: fschg ! encoding: [0xfd,0xf3]
	fschg
! CHECK: frchg ! encoding: [0xfd,0xfb]
	frchg
