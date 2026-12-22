! RUN: llvm-mc -triple=sheb-unknown-elf -mcpu=sh5 -mattr=+shmedia -show-encoding \
! RUN:   %s | FileCheck %s
! RUN: llvm-mc -triple=sheb-unknown-elf -mcpu=sh5 -mattr=+shmedia -filetype=obj \
! RUN:   %s -o - | llvm-objdump -d --mattr=+shmedia --no-show-raw-insn - \
! RUN:   | FileCheck %s --check-prefix=DIS
! RUN: llvm-mc -triple=sh4el-unknown-elf -mcpu=sh5 -mattr=+shmedia -filetype=obj \
! RUN:   %s -o - | llvm-objdump -d --mattr=+shmedia - \
! RUN:   | FileCheck %s --check-prefix=LE

! All SH-5 SHmedia instructions, one form of each. The bytes agree with
! GNU as 2.30 (sh64-elf, --isa=shmedia --abi=32).

! CHECK: add r1,r2,r3 ! encoding: [0x00,0x19,0x08,0x30]
! DIS: add r1,r2,r3
! A little-endian word has the low byte first.
! LE: 30 08 19 00 add r1,r2,r3
add r1,r2,r3
! CHECK: add.l r1,r2,r3 ! encoding: [0x00,0x18,0x08,0x30]
! DIS: add.l r1,r2,r3
add.l r1,r2,r3
! CHECK: addi r1,2,r3 ! encoding: [0xd0,0x10,0x08,0x30]
! DIS: addi r1,2,r3
addi r1,2,r3
! CHECK: addi.l r1,2,r3 ! encoding: [0xd4,0x10,0x08,0x30]
! DIS: addi.l r1,2,r3
addi.l r1,2,r3
! CHECK: addz.l r1,r2,r3 ! encoding: [0x00,0x1c,0x08,0x30]
! DIS: addz.l r1,r2,r3
addz.l r1,r2,r3
! CHECK: alloco r7,-32 ! encoding: [0xe0,0x74,0xff,0xf0]
! DIS: alloco r7,-32
alloco r7,-32
! CHECK: and r1,r2,r3 ! encoding: [0x04,0x1b,0x08,0x30]
! DIS: and r1,r2,r3
and r1,r2,r3
! CHECK: andc r1,r2,r3 ! encoding: [0x04,0x1f,0x08,0x30]
! DIS: andc r1,r2,r3
andc r1,r2,r3
! CHECK: andi r1,2,r3 ! encoding: [0xd8,0x10,0x08,0x30]
! DIS: andi r1,2,r3
andi r1,2,r3
! CHECK: beq/l r21,r21,tr5 ! encoding: [0x65,0x51,0x56,0x50]
! DIS: beq/l r21,r21,tr5
beq/l r21,r21,tr5
! CHECK: beq/u r8,r63,tr0 ! encoding: [0x64,0x81,0xfc,0x00]
! DIS: beq/u r8,r63,tr0
beq/u r8,r63,tr0
! CHECK: beqi/l r21,21,tr5 ! encoding: [0xe5,0x51,0x56,0x50]
! DIS: beqi/l r21,21,tr5
beqi/l r21,21,tr5
! CHECK: beqi/u r8,-1,tr0 ! encoding: [0xe4,0x81,0xfc,0x00]
! DIS: beqi/u r8,-1,tr0
beqi/u r8,-1,tr0
! CHECK: bge/l r21,r21,tr5 ! encoding: [0x65,0x53,0x56,0x50]
! DIS: bge/l r21,r21,tr5
bge/l r21,r21,tr5
! CHECK: bge/u r8,r63,tr0 ! encoding: [0x64,0x83,0xfc,0x00]
! DIS: bge/u r8,r63,tr0
bge/u r8,r63,tr0
! CHECK: bgeu/l r21,r21,tr5 ! encoding: [0x65,0x5b,0x56,0x50]
! DIS: bgeu/l r21,r21,tr5
bgeu/l r21,r21,tr5
! CHECK: bgeu/u r8,r63,tr0 ! encoding: [0x64,0x8b,0xfc,0x00]
! DIS: bgeu/u r8,r63,tr0
bgeu/u r8,r63,tr0
! CHECK: bgt/l r21,r21,tr5 ! encoding: [0x65,0x57,0x56,0x50]
! DIS: bgt/l r21,r21,tr5
bgt/l r21,r21,tr5
! CHECK: bgt/u r8,r63,tr0 ! encoding: [0x64,0x87,0xfc,0x00]
! DIS: bgt/u r8,r63,tr0
bgt/u r8,r63,tr0
! CHECK: bgtu/l r21,r21,tr5 ! encoding: [0x65,0x5f,0x56,0x50]
! DIS: bgtu/l r21,r21,tr5
bgtu/l r21,r21,tr5
! CHECK: bgtu/u r8,r63,tr0 ! encoding: [0x64,0x8f,0xfc,0x00]
! DIS: bgtu/u r8,r63,tr0
bgtu/u r8,r63,tr0
! CHECK: blink tr2,r40 ! encoding: [0x44,0x21,0xfe,0x80]
! DIS: blink tr2,r40
blink tr2,r40
! CHECK: bne/l r21,r21,tr5 ! encoding: [0x65,0x55,0x56,0x50]
! DIS: bne/l r21,r21,tr5
bne/l r21,r21,tr5
! CHECK: bne/u r8,r63,tr0 ! encoding: [0x64,0x85,0xfc,0x00]
! DIS: bne/u r8,r63,tr0
bne/u r8,r63,tr0
! CHECK: bnei/l r21,21,tr5 ! encoding: [0xe5,0x55,0x56,0x50]
! DIS: bnei/l r21,21,tr5
bnei/l r21,21,tr5
! CHECK: bnei/u r8,-1,tr0 ! encoding: [0xe4,0x85,0xfc,0x00]
! DIS: bnei/u r8,-1,tr0
bnei/u r8,-1,tr0
! CHECK: brk ! encoding: [0x6f,0xf5,0xff,0xf0]
! DIS: brk
brk
! CHECK: byterev r5,r9 ! encoding: [0x00,0x5f,0xfc,0x90]
! DIS: byterev r5,r9
byterev r5,r9
! CHECK: cmpeq r1,r2,r3 ! encoding: [0x00,0x11,0x08,0x30]
! DIS: cmpeq r1,r2,r3
cmpeq r1,r2,r3
! CHECK: cmpgt r1,r2,r3 ! encoding: [0x00,0x13,0x08,0x30]
! DIS: cmpgt r1,r2,r3
cmpgt r1,r2,r3
! CHECK: cmpgtu r1,r2,r3 ! encoding: [0x00,0x17,0x08,0x30]
! DIS: cmpgtu r1,r2,r3
cmpgtu r1,r2,r3
! CHECK: cmveq r1,r2,r3 ! encoding: [0x20,0x11,0x08,0x30]
! DIS: cmveq r1,r2,r3
cmveq r1,r2,r3
! CHECK: cmvne r1,r2,r3 ! encoding: [0x20,0x15,0x08,0x30]
! DIS: cmvne r1,r2,r3
cmvne r1,r2,r3
! CHECK: fabs.d dr16,dr48 ! encoding: [0x19,0x01,0x43,0x00]
! DIS: fabs.d dr16,dr48
fabs.d dr16,dr48
! CHECK: fabs.s fr1,fr3 ! encoding: [0x18,0x10,0x04,0x30]
! DIS: fabs.s fr1,fr3
fabs.s fr1,fr3
! CHECK: fadd.d dr16,dr32,dr48 ! encoding: [0x35,0x01,0x83,0x00]
! DIS: fadd.d dr16,dr32,dr48
fadd.d dr16,dr32,dr48
! CHECK: fadd.s fr1,fr2,fr3 ! encoding: [0x34,0x10,0x08,0x30]
! DIS: fadd.s fr1,fr2,fr3
fadd.s fr1,fr2,fr3
! CHECK: fcmpeq.d dr16,dr32,r48 ! encoding: [0x31,0x09,0x83,0x00]
! DIS: fcmpeq.d dr16,dr32,r48
fcmpeq.d dr16,dr32,r48
! CHECK: fcmpeq.s fr1,fr2,r3 ! encoding: [0x30,0x18,0x08,0x30]
! DIS: fcmpeq.s fr1,fr2,r3
fcmpeq.s fr1,fr2,r3
! CHECK: fcmpge.d dr16,dr32,r48 ! encoding: [0x31,0x0f,0x83,0x00]
! DIS: fcmpge.d dr16,dr32,r48
fcmpge.d dr16,dr32,r48
! CHECK: fcmpge.s fr1,fr2,r3 ! encoding: [0x30,0x1e,0x08,0x30]
! DIS: fcmpge.s fr1,fr2,r3
fcmpge.s fr1,fr2,r3
! CHECK: fcmpgt.d dr16,dr32,r48 ! encoding: [0x31,0x0d,0x83,0x00]
! DIS: fcmpgt.d dr16,dr32,r48
fcmpgt.d dr16,dr32,r48
! CHECK: fcmpgt.s fr1,fr2,r3 ! encoding: [0x30,0x1c,0x08,0x30]
! DIS: fcmpgt.s fr1,fr2,r3
fcmpgt.s fr1,fr2,r3
! CHECK: fcmpun.d dr16,dr32,r48 ! encoding: [0x31,0x0b,0x83,0x00]
! DIS: fcmpun.d dr16,dr32,r48
fcmpun.d dr16,dr32,r48
! CHECK: fcmpun.s fr1,fr2,r3 ! encoding: [0x30,0x1a,0x08,0x30]
! DIS: fcmpun.s fr1,fr2,r3
fcmpun.s fr1,fr2,r3
! CHECK: fcnv.ds dr16,fr48 ! encoding: [0x39,0x07,0x43,0x00]
! DIS: fcnv.ds dr16,fr48
fcnv.ds dr16,fr48
! CHECK: fcnv.sd fr16,dr48 ! encoding: [0x39,0x06,0x43,0x00]
! DIS: fcnv.sd fr16,dr48
fcnv.sd fr16,dr48
! CHECK: fdiv.d dr16,dr32,dr48 ! encoding: [0x35,0x05,0x83,0x00]
! DIS: fdiv.d dr16,dr32,dr48
fdiv.d dr16,dr32,dr48
! CHECK: fdiv.s fr1,fr2,fr3 ! encoding: [0x34,0x14,0x08,0x30]
! DIS: fdiv.s fr1,fr2,fr3
fdiv.s fr1,fr2,fr3
! CHECK: fgetscr fr63 ! encoding: [0x1f,0xf2,0xff,0xf0]
! DIS: fgetscr fr63
fgetscr fr63
! CHECK: fipr.s fv16,fv32,fr48 ! encoding: [0x15,0x06,0x83,0x00]
! DIS: fipr.s fv16,fv32,fr48
fipr.s fv16,fv32,fr48
! CHECK: fld.d r16,256,dr48 ! encoding: [0x9d,0x00,0x83,0x00]
! DIS: fld.d r16,256,dr48
fld.d r16,256,dr48
! CHECK: fld.p r16,256,fp48 ! encoding: [0x99,0x00,0x83,0x00]
! DIS: fld.p r16,256,fp48
fld.p r16,256,fp48
! CHECK: fld.s r1,8,fr3 ! encoding: [0x94,0x10,0x08,0x30]
! DIS: fld.s r1,8,fr3
fld.s r1,8,fr3
! CHECK: fldx.d r16,r32,dr48 ! encoding: [0x1d,0x09,0x83,0x00]
! DIS: fldx.d r16,r32,dr48
fldx.d r16,r32,dr48
! CHECK: fldx.p r16,r32,fp48 ! encoding: [0x1d,0x0d,0x83,0x00]
! DIS: fldx.p r16,r32,fp48
fldx.p r16,r32,fp48
! CHECK: fldx.s r1,r2,fr3 ! encoding: [0x1c,0x18,0x08,0x30]
! DIS: fldx.s r1,r2,fr3
fldx.s r1,r2,fr3
! CHECK: float.ld fr16,dr48 ! encoding: [0x39,0x0e,0x43,0x00]
! DIS: float.ld fr16,dr48
float.ld fr16,dr48
! CHECK: float.ls fr1,fr3 ! encoding: [0x38,0x1c,0x04,0x30]
! DIS: float.ls fr1,fr3
float.ls fr1,fr3
! CHECK: float.qd dr16,dr48 ! encoding: [0x39,0x0d,0x43,0x00]
! DIS: float.qd dr16,dr48
float.qd dr16,dr48
! CHECK: float.qs dr16,fr48 ! encoding: [0x39,0x0f,0x43,0x00]
! DIS: float.qs dr16,fr48
float.qs dr16,fr48
! CHECK: fmac.s fr1,fr2,fr3 ! encoding: [0x34,0x1e,0x08,0x30]
! DIS: fmac.s fr1,fr2,fr3
fmac.s fr1,fr2,fr3
! CHECK: fmov.d dr16,dr48 ! encoding: [0x39,0x01,0x43,0x00]
! DIS: fmov.d dr16,dr48
fmov.d dr16,dr48
! CHECK: fmov.dq dr16,r48 ! encoding: [0x31,0x01,0x43,0x00]
! DIS: fmov.dq dr16,r48
fmov.dq dr16,r48
! CHECK: fmov.ls r5,fr9 ! encoding: [0x1c,0x50,0xfc,0x90]
! DIS: fmov.ls r5,fr9
fmov.ls r5,fr9
! CHECK: fmov.qd r2,dr40 ! encoding: [0x1c,0x21,0xfe,0x80]
! DIS: fmov.qd r2,dr40
fmov.qd r2,dr40
! CHECK: fmov.s fr1,fr3 ! encoding: [0x38,0x10,0x04,0x30]
! DIS: fmov.s fr1,fr3
fmov.s fr1,fr3
! CHECK: fmov.sl fr1,r3 ! encoding: [0x30,0x10,0x04,0x30]
! DIS: fmov.sl fr1,r3
fmov.sl fr1,r3
! CHECK: fmul.d dr16,dr32,dr48 ! encoding: [0x35,0x07,0x83,0x00]
! DIS: fmul.d dr16,dr32,dr48
fmul.d dr16,dr32,dr48
! CHECK: fmul.s fr1,fr2,fr3 ! encoding: [0x34,0x16,0x08,0x30]
! DIS: fmul.s fr1,fr2,fr3
fmul.s fr1,fr2,fr3
! CHECK: fneg.d dr16,dr48 ! encoding: [0x19,0x03,0x43,0x00]
! DIS: fneg.d dr16,dr48
fneg.d dr16,dr48
! CHECK: fneg.s fr1,fr3 ! encoding: [0x18,0x12,0x04,0x30]
! DIS: fneg.s fr1,fr3
fneg.s fr1,fr3
! CHECK: fputscr fr7 ! encoding: [0x30,0x72,0x1f,0xf0]
! DIS: fputscr fr7
fputscr fr7
! CHECK: fsqrt.d dr16,dr48 ! encoding: [0x39,0x05,0x43,0x00]
! DIS: fsqrt.d dr16,dr48
fsqrt.d dr16,dr48
! CHECK: fsqrt.s fr1,fr3 ! encoding: [0x38,0x14,0x04,0x30]
! DIS: fsqrt.s fr1,fr3
fsqrt.s fr1,fr3
! CHECK: fst.d r16,256,dr48 ! encoding: [0xbd,0x00,0x83,0x00]
! DIS: fst.d r16,256,dr48
fst.d r16,256,dr48
! CHECK: fst.p r16,256,fp48 ! encoding: [0xb9,0x00,0x83,0x00]
! DIS: fst.p r16,256,fp48
fst.p r16,256,fp48
! CHECK: fst.s r1,8,fr3 ! encoding: [0xb4,0x10,0x08,0x30]
! DIS: fst.s r1,8,fr3
fst.s r1,8,fr3
! CHECK: fstx.d r16,r32,dr48 ! encoding: [0x3d,0x09,0x83,0x00]
! DIS: fstx.d r16,r32,dr48
fstx.d r16,r32,dr48
! CHECK: fstx.p r16,r32,fp48 ! encoding: [0x3d,0x0d,0x83,0x00]
! DIS: fstx.p r16,r32,fp48
fstx.p r16,r32,fp48
! CHECK: fstx.s r1,r2,fr3 ! encoding: [0x3c,0x18,0x08,0x30]
! DIS: fstx.s r1,r2,fr3
fstx.s r1,r2,fr3
! CHECK: fsub.d dr16,dr32,dr48 ! encoding: [0x35,0x03,0x83,0x00]
! DIS: fsub.d dr16,dr32,dr48
fsub.d dr16,dr32,dr48
! CHECK: fsub.s fr1,fr2,fr3 ! encoding: [0x34,0x12,0x08,0x30]
! DIS: fsub.s fr1,fr2,fr3
fsub.s fr1,fr2,fr3
! CHECK: ftrc.dl dr16,fr48 ! encoding: [0x39,0x0b,0x43,0x00]
! DIS: ftrc.dl dr16,fr48
ftrc.dl dr16,fr48
! CHECK: ftrc.dq dr16,dr48 ! encoding: [0x39,0x09,0x43,0x00]
! DIS: ftrc.dq dr16,dr48
ftrc.dq dr16,dr48
! CHECK: ftrc.sl fr1,fr3 ! encoding: [0x38,0x18,0x04,0x30]
! DIS: ftrc.sl fr1,fr3
ftrc.sl fr1,fr3
! CHECK: ftrc.sq fr16,dr48 ! encoding: [0x39,0x0a,0x43,0x00]
! DIS: ftrc.sq fr16,dr48
ftrc.sq fr16,dr48
! CHECK: ftrv.s mtrx32,fv0,fv16 ! encoding: [0x16,0x0e,0x01,0x00]
! DIS: ftrv.s mtrx32,fv0,fv16
ftrv.s mtrx32,fv0,fv16
! CHECK: getcfg r1,2,r3 ! encoding: [0xc0,0x1f,0x08,0x30]
! DIS: getcfg r1,2,r3
getcfg r1,2,r3
! CHECK: getcon expevt,r9 ! encoding: [0x24,0x5f,0xfc,0x90]
! DIS: getcon expevt,r9
getcon expevt,r9
! CHECK: gettr tr2,r40 ! encoding: [0x44,0x25,0xfe,0x80]
! DIS: gettr tr2,r40
gettr tr2,r40
! CHECK: icbi r7,-32 ! encoding: [0xe0,0x75,0xff,0xf0]
! DIS: icbi r7,-32
icbi r7,-32
! CHECK: ld.b r1,2,r3 ! encoding: [0x80,0x10,0x08,0x30]
! DIS: ld.b r1,2,r3
ld.b r1,2,r3
! CHECK: ld.l r1,8,r3 ! encoding: [0x88,0x10,0x08,0x30]
! DIS: ld.l r1,8,r3
ld.l r1,8,r3
! CHECK: ld.q r1,16,r3 ! encoding: [0x8c,0x10,0x08,0x30]
! DIS: ld.q r1,16,r3
ld.q r1,16,r3
! CHECK: ld.ub r1,2,r3 ! encoding: [0x90,0x10,0x08,0x30]
! DIS: ld.ub r1,2,r3
ld.ub r1,2,r3
! CHECK: ld.uw r1,4,r3 ! encoding: [0xb0,0x10,0x08,0x30]
! DIS: ld.uw r1,4,r3
ld.uw r1,4,r3
! CHECK: ld.w r1,4,r3 ! encoding: [0x84,0x10,0x08,0x30]
! DIS: ld.w r1,4,r3
ld.w r1,4,r3
! CHECK: ldhi.l r1,2,r3 ! encoding: [0xc0,0x16,0x08,0x30]
! DIS: ldhi.l r1,2,r3
ldhi.l r1,2,r3
! CHECK: ldhi.q r1,2,r3 ! encoding: [0xc0,0x17,0x08,0x30]
! DIS: ldhi.q r1,2,r3
ldhi.q r1,2,r3
! CHECK: ldlo.l r1,2,r3 ! encoding: [0xc0,0x12,0x08,0x30]
! DIS: ldlo.l r1,2,r3
ldlo.l r1,2,r3
! CHECK: ldlo.q r1,2,r3 ! encoding: [0xc0,0x13,0x08,0x30]
! DIS: ldlo.q r1,2,r3
ldlo.q r1,2,r3
! CHECK: ldx.b r1,r2,r3 ! encoding: [0x40,0x10,0x08,0x30]
! DIS: ldx.b r1,r2,r3
ldx.b r1,r2,r3
! CHECK: ldx.l r1,r2,r3 ! encoding: [0x40,0x12,0x08,0x30]
! DIS: ldx.l r1,r2,r3
ldx.l r1,r2,r3
! CHECK: ldx.q r1,r2,r3 ! encoding: [0x40,0x13,0x08,0x30]
! DIS: ldx.q r1,r2,r3
ldx.q r1,r2,r3
! CHECK: ldx.ub r1,r2,r3 ! encoding: [0x40,0x14,0x08,0x30]
! DIS: ldx.ub r1,r2,r3
ldx.ub r1,r2,r3
! CHECK: ldx.uw r1,r2,r3 ! encoding: [0x40,0x15,0x08,0x30]
! DIS: ldx.uw r1,r2,r3
ldx.uw r1,r2,r3
! CHECK: ldx.w r1,r2,r3 ! encoding: [0x40,0x11,0x08,0x30]
! DIS: ldx.w r1,r2,r3
ldx.w r1,r2,r3
! CHECK: mabs.l r5,r9 ! encoding: [0x28,0x5a,0xfc,0x90]
! DIS: mabs.l r5,r9
mabs.l r5,r9
! CHECK: mabs.w r5,r9 ! encoding: [0x28,0x59,0xfc,0x90]
! DIS: mabs.w r5,r9
mabs.w r5,r9
! CHECK: madd.l r1,r2,r3 ! encoding: [0x08,0x12,0x08,0x30]
! DIS: madd.l r1,r2,r3
madd.l r1,r2,r3
! CHECK: madd.w r1,r2,r3 ! encoding: [0x08,0x11,0x08,0x30]
! DIS: madd.w r1,r2,r3
madd.w r1,r2,r3
! CHECK: madds.l r1,r2,r3 ! encoding: [0x08,0x16,0x08,0x30]
! DIS: madds.l r1,r2,r3
madds.l r1,r2,r3
! CHECK: madds.ub r1,r2,r3 ! encoding: [0x08,0x14,0x08,0x30]
! DIS: madds.ub r1,r2,r3
madds.ub r1,r2,r3
! CHECK: madds.w r1,r2,r3 ! encoding: [0x08,0x15,0x08,0x30]
! DIS: madds.w r1,r2,r3
madds.w r1,r2,r3
! CHECK: mcmpeq.b r1,r2,r3 ! encoding: [0x28,0x10,0x08,0x30]
! DIS: mcmpeq.b r1,r2,r3
mcmpeq.b r1,r2,r3
! CHECK: mcmpeq.l r1,r2,r3 ! encoding: [0x28,0x12,0x08,0x30]
! DIS: mcmpeq.l r1,r2,r3
mcmpeq.l r1,r2,r3
! CHECK: mcmpeq.w r1,r2,r3 ! encoding: [0x28,0x11,0x08,0x30]
! DIS: mcmpeq.w r1,r2,r3
mcmpeq.w r1,r2,r3
! CHECK: mcmpgt.l r1,r2,r3 ! encoding: [0x28,0x16,0x08,0x30]
! DIS: mcmpgt.l r1,r2,r3
mcmpgt.l r1,r2,r3
! CHECK: mcmpgt.ub r1,r2,r3 ! encoding: [0x28,0x14,0x08,0x30]
! DIS: mcmpgt.ub r1,r2,r3
mcmpgt.ub r1,r2,r3
! CHECK: mcmpgt.w r1,r2,r3 ! encoding: [0x28,0x15,0x08,0x30]
! DIS: mcmpgt.w r1,r2,r3
mcmpgt.w r1,r2,r3
! CHECK: mcmv r1,r2,r3 ! encoding: [0x48,0x13,0x08,0x30]
! DIS: mcmv r1,r2,r3
mcmv r1,r2,r3
! CHECK: mcnvs.lw r1,r2,r3 ! encoding: [0x4c,0x1d,0x08,0x30]
! DIS: mcnvs.lw r1,r2,r3
mcnvs.lw r1,r2,r3
! CHECK: mcnvs.wb r1,r2,r3 ! encoding: [0x4c,0x18,0x08,0x30]
! DIS: mcnvs.wb r1,r2,r3
mcnvs.wb r1,r2,r3
! CHECK: mcnvs.wub r1,r2,r3 ! encoding: [0x4c,0x1c,0x08,0x30]
! DIS: mcnvs.wub r1,r2,r3
mcnvs.wub r1,r2,r3
! CHECK: mextr1 r1,r2,r3 ! encoding: [0x28,0x17,0x08,0x30]
! DIS: mextr1 r1,r2,r3
mextr1 r1,r2,r3
! CHECK: mextr2 r1,r2,r3 ! encoding: [0x28,0x1b,0x08,0x30]
! DIS: mextr2 r1,r2,r3
mextr2 r1,r2,r3
! CHECK: mextr3 r1,r2,r3 ! encoding: [0x28,0x1f,0x08,0x30]
! DIS: mextr3 r1,r2,r3
mextr3 r1,r2,r3
! CHECK: mextr4 r1,r2,r3 ! encoding: [0x2c,0x13,0x08,0x30]
! DIS: mextr4 r1,r2,r3
mextr4 r1,r2,r3
! CHECK: mextr5 r1,r2,r3 ! encoding: [0x2c,0x17,0x08,0x30]
! DIS: mextr5 r1,r2,r3
mextr5 r1,r2,r3
! CHECK: mextr6 r1,r2,r3 ! encoding: [0x2c,0x1b,0x08,0x30]
! DIS: mextr6 r1,r2,r3
mextr6 r1,r2,r3
! CHECK: mextr7 r1,r2,r3 ! encoding: [0x2c,0x1f,0x08,0x30]
! DIS: mextr7 r1,r2,r3
mextr7 r1,r2,r3
! CHECK: mmacfx.wl r1,r2,r3 ! encoding: [0x48,0x11,0x08,0x30]
! DIS: mmacfx.wl r1,r2,r3
mmacfx.wl r1,r2,r3
! CHECK: mmacnfx.wl r1,r2,r3 ! encoding: [0x48,0x15,0x08,0x30]
! DIS: mmacnfx.wl r1,r2,r3
mmacnfx.wl r1,r2,r3
! CHECK: mmul.l r1,r2,r3 ! encoding: [0x4c,0x12,0x08,0x30]
! DIS: mmul.l r1,r2,r3
mmul.l r1,r2,r3
! CHECK: mmul.w r1,r2,r3 ! encoding: [0x4c,0x11,0x08,0x30]
! DIS: mmul.w r1,r2,r3
mmul.w r1,r2,r3
! CHECK: mmulfx.l r1,r2,r3 ! encoding: [0x4c,0x16,0x08,0x30]
! DIS: mmulfx.l r1,r2,r3
mmulfx.l r1,r2,r3
! CHECK: mmulfx.w r1,r2,r3 ! encoding: [0x4c,0x15,0x08,0x30]
! DIS: mmulfx.w r1,r2,r3
mmulfx.w r1,r2,r3
! CHECK: mmulfxrp.w r1,r2,r3 ! encoding: [0x4c,0x19,0x08,0x30]
! DIS: mmulfxrp.w r1,r2,r3
mmulfxrp.w r1,r2,r3
! CHECK: mmulhi.wl r1,r2,r3 ! encoding: [0x4c,0x1e,0x08,0x30]
! DIS: mmulhi.wl r1,r2,r3
mmulhi.wl r1,r2,r3
! CHECK: mmullo.wl r1,r2,r3 ! encoding: [0x4c,0x1a,0x08,0x30]
! DIS: mmullo.wl r1,r2,r3
mmullo.wl r1,r2,r3
! CHECK: mmulsum.wq r1,r2,r3 ! encoding: [0x48,0x19,0x08,0x30]
! DIS: mmulsum.wq r1,r2,r3
mmulsum.wq r1,r2,r3
! CHECK: movi 1026,r3 ! encoding: [0xcc,0x10,0x08,0x30]
! DIS: movi 1026,r3
movi 1026,r3
! CHECK: mperm.w r1,r2,r3 ! encoding: [0x28,0x1d,0x08,0x30]
! DIS: mperm.w r1,r2,r3
mperm.w r1,r2,r3
! CHECK: msad.ubq r1,r2,r3 ! encoding: [0x48,0x10,0x08,0x30]
! DIS: msad.ubq r1,r2,r3
msad.ubq r1,r2,r3
! CHECK: mshalds.l r1,r2,r3 ! encoding: [0x0c,0x16,0x08,0x30]
! DIS: mshalds.l r1,r2,r3
mshalds.l r1,r2,r3
! CHECK: mshalds.w r1,r2,r3 ! encoding: [0x0c,0x15,0x08,0x30]
! DIS: mshalds.w r1,r2,r3
mshalds.w r1,r2,r3
! CHECK: mshard.l r1,r2,r3 ! encoding: [0x0c,0x1a,0x08,0x30]
! DIS: mshard.l r1,r2,r3
mshard.l r1,r2,r3
! CHECK: mshard.w r1,r2,r3 ! encoding: [0x0c,0x19,0x08,0x30]
! DIS: mshard.w r1,r2,r3
mshard.w r1,r2,r3
! CHECK: mshards.q r1,r2,r3 ! encoding: [0x0c,0x1b,0x08,0x30]
! DIS: mshards.q r1,r2,r3
mshards.q r1,r2,r3
! CHECK: mshfhi.b r1,r2,r3 ! encoding: [0x2c,0x14,0x08,0x30]
! DIS: mshfhi.b r1,r2,r3
mshfhi.b r1,r2,r3
! CHECK: mshfhi.l r1,r2,r3 ! encoding: [0x2c,0x16,0x08,0x30]
! DIS: mshfhi.l r1,r2,r3
mshfhi.l r1,r2,r3
! CHECK: mshfhi.w r1,r2,r3 ! encoding: [0x2c,0x15,0x08,0x30]
! DIS: mshfhi.w r1,r2,r3
mshfhi.w r1,r2,r3
! CHECK: mshflo.b r1,r2,r3 ! encoding: [0x2c,0x10,0x08,0x30]
! DIS: mshflo.b r1,r2,r3
mshflo.b r1,r2,r3
! CHECK: mshflo.l r1,r2,r3 ! encoding: [0x2c,0x12,0x08,0x30]
! DIS: mshflo.l r1,r2,r3
mshflo.l r1,r2,r3
! CHECK: mshflo.w r1,r2,r3 ! encoding: [0x2c,0x11,0x08,0x30]
! DIS: mshflo.w r1,r2,r3
mshflo.w r1,r2,r3
! CHECK: mshlld.l r1,r2,r3 ! encoding: [0x0c,0x12,0x08,0x30]
! DIS: mshlld.l r1,r2,r3
mshlld.l r1,r2,r3
! CHECK: mshlld.w r1,r2,r3 ! encoding: [0x0c,0x11,0x08,0x30]
! DIS: mshlld.w r1,r2,r3
mshlld.w r1,r2,r3
! CHECK: mshlrd.l r1,r2,r3 ! encoding: [0x0c,0x1e,0x08,0x30]
! DIS: mshlrd.l r1,r2,r3
mshlrd.l r1,r2,r3
! CHECK: mshlrd.w r1,r2,r3 ! encoding: [0x0c,0x1d,0x08,0x30]
! DIS: mshlrd.w r1,r2,r3
mshlrd.w r1,r2,r3
! CHECK: msub.l r1,r2,r3 ! encoding: [0x08,0x1a,0x08,0x30]
! DIS: msub.l r1,r2,r3
msub.l r1,r2,r3
! CHECK: msub.w r1,r2,r3 ! encoding: [0x08,0x19,0x08,0x30]
! DIS: msub.w r1,r2,r3
msub.w r1,r2,r3
! CHECK: msubs.l r1,r2,r3 ! encoding: [0x08,0x1e,0x08,0x30]
! DIS: msubs.l r1,r2,r3
msubs.l r1,r2,r3
! CHECK: msubs.ub r1,r2,r3 ! encoding: [0x08,0x1c,0x08,0x30]
! DIS: msubs.ub r1,r2,r3
msubs.ub r1,r2,r3
! CHECK: msubs.w r1,r2,r3 ! encoding: [0x08,0x1d,0x08,0x30]
! DIS: msubs.w r1,r2,r3
msubs.w r1,r2,r3
! CHECK: muls.l r1,r2,r3 ! encoding: [0x04,0x1e,0x08,0x30]
! DIS: muls.l r1,r2,r3
muls.l r1,r2,r3
! CHECK: mulu.l r1,r2,r3 ! encoding: [0x00,0x1e,0x08,0x30]
! DIS: mulu.l r1,r2,r3
mulu.l r1,r2,r3
! CHECK: nop ! encoding: [0x6f,0xf0,0xff,0xf0]
! DIS: nop
nop
! CHECK: nsb r5,r9 ! encoding: [0x00,0x5d,0xfc,0x90]
! DIS: nsb r5,r9
nsb r5,r9
! CHECK: ocbi r7,-32 ! encoding: [0xe0,0x79,0xff,0xf0]
! DIS: ocbi r7,-32
ocbi r7,-32
! CHECK: ocbp r7,-32 ! encoding: [0xe0,0x78,0xff,0xf0]
! DIS: ocbp r7,-32
ocbp r7,-32
! CHECK: ocbwb r7,-32 ! encoding: [0xe0,0x7c,0xff,0xf0]
! DIS: ocbwb r7,-32
ocbwb r7,-32
! CHECK: or r1,r2,r3 ! encoding: [0x04,0x19,0x08,0x30]
! DIS: or r1,r2,r3
or r1,r2,r3
! CHECK: ori r1,2,r3 ! encoding: [0xdc,0x10,0x08,0x30]
! DIS: ori r1,2,r3
ori r1,2,r3
! CHECK: prefi r7,-32 ! encoding: [0xe0,0x71,0xff,0xf0]
! DIS: prefi r7,-32
prefi r7,-32
! CHECK: ptabs/l r5,tr1 ! encoding: [0x6b,0xf1,0x16,0x10]
ptabs/l r5,tr1
! CHECK: ptabs/u r40,tr2 ! encoding: [0x6b,0xf1,0xa0,0x20]
ptabs/u r40,tr2
! CHECK: ptrel/l r5,tr1 ! encoding: [0x6b,0xf5,0x16,0x10]
! DIS: ptrel/l r5,tr1
ptrel/l r5,tr1
! CHECK: ptrel/u r40,tr2 ! encoding: [0x6b,0xf5,0xa0,0x20]
! DIS: ptrel/u r40,tr2
ptrel/u r40,tr2
! CHECK: putcfg r1,2,r3 ! encoding: [0xe0,0x1f,0x08,0x30]
! DIS: putcfg r1,2,r3
putcfg r1,2,r3
! CHECK: putcon r5,pspc ! encoding: [0x6c,0x5f,0xfc,0x90]
! DIS: putcon r5,pspc
putcon r5,pspc
! CHECK: rte ! encoding: [0x6f,0xf3,0xff,0xf0]
! DIS: rte
rte
! CHECK: shard r1,r2,r3 ! encoding: [0x04,0x17,0x08,0x30]
! DIS: shard r1,r2,r3
shard r1,r2,r3
! CHECK: shard.l r1,r2,r3 ! encoding: [0x04,0x16,0x08,0x30]
! DIS: shard.l r1,r2,r3
shard.l r1,r2,r3
! CHECK: shari r1,2,r3 ! encoding: [0xc4,0x17,0x08,0x30]
! DIS: shari r1,2,r3
shari r1,2,r3
! CHECK: shari.l r1,2,r3 ! encoding: [0xc4,0x16,0x08,0x30]
! DIS: shari.l r1,2,r3
shari.l r1,2,r3
! CHECK: shlld r1,r2,r3 ! encoding: [0x04,0x11,0x08,0x30]
! DIS: shlld r1,r2,r3
shlld r1,r2,r3
! CHECK: shlld.l r1,r2,r3 ! encoding: [0x04,0x10,0x08,0x30]
! DIS: shlld.l r1,r2,r3
shlld.l r1,r2,r3
! CHECK: shlli r1,2,r3 ! encoding: [0xc4,0x11,0x08,0x30]
! DIS: shlli r1,2,r3
shlli r1,2,r3
! CHECK: shlli.l r4,8,r12 ! encoding: [0xc4,0x40,0x20,0xc0]
! DIS: shlli.l r4,8,r12
shlli.l r4,8,r12
! CHECK: shlrd r1,r2,r3 ! encoding: [0x04,0x13,0x08,0x30]
! DIS: shlrd r1,r2,r3
shlrd r1,r2,r3
! CHECK: shlrd.l r1,r2,r3 ! encoding: [0x04,0x12,0x08,0x30]
! DIS: shlrd.l r1,r2,r3
shlrd.l r1,r2,r3
! CHECK: shlri r1,2,r3 ! encoding: [0xc4,0x13,0x08,0x30]
! DIS: shlri r1,2,r3
shlri r1,2,r3
! CHECK: shlri.l r4,8,r12 ! encoding: [0xc4,0x42,0x20,0xc0]
! DIS: shlri.l r4,8,r12
shlri.l r4,8,r12
! CHECK: shori 1026,r3 ! encoding: [0xc8,0x10,0x08,0x30]
! DIS: shori 1026,r3
shori 1026,r3
! CHECK: sleep ! encoding: [0x6f,0xf7,0xff,0xf0]
! DIS: sleep
sleep
! CHECK: st.b r1,2,r3 ! encoding: [0xa0,0x10,0x08,0x30]
! DIS: st.b r1,2,r3
st.b r1,2,r3
! CHECK: st.l r1,8,r3 ! encoding: [0xa8,0x10,0x08,0x30]
! DIS: st.l r1,8,r3
st.l r1,8,r3
! CHECK: st.q r1,16,r3 ! encoding: [0xac,0x10,0x08,0x30]
! DIS: st.q r1,16,r3
st.q r1,16,r3
! CHECK: st.w r1,4,r3 ! encoding: [0xa4,0x10,0x08,0x30]
! DIS: st.w r1,4,r3
st.w r1,4,r3
! CHECK: sthi.l r1,2,r3 ! encoding: [0xe0,0x16,0x08,0x30]
! DIS: sthi.l r1,2,r3
sthi.l r1,2,r3
! CHECK: sthi.q r1,2,r3 ! encoding: [0xe0,0x17,0x08,0x30]
! DIS: sthi.q r1,2,r3
sthi.q r1,2,r3
! CHECK: stlo.l r1,2,r3 ! encoding: [0xe0,0x12,0x08,0x30]
! DIS: stlo.l r1,2,r3
stlo.l r1,2,r3
! CHECK: stlo.q r1,2,r3 ! encoding: [0xe0,0x13,0x08,0x30]
! DIS: stlo.q r1,2,r3
stlo.q r1,2,r3
! CHECK: stx.b r1,r2,r3 ! encoding: [0x60,0x10,0x08,0x30]
! DIS: stx.b r1,r2,r3
stx.b r1,r2,r3
! CHECK: stx.l r1,r2,r3 ! encoding: [0x60,0x12,0x08,0x30]
! DIS: stx.l r1,r2,r3
stx.l r1,r2,r3
! CHECK: stx.q r1,r2,r3 ! encoding: [0x60,0x13,0x08,0x30]
! DIS: stx.q r1,r2,r3
stx.q r1,r2,r3
! CHECK: stx.w r1,r2,r3 ! encoding: [0x60,0x11,0x08,0x30]
! DIS: stx.w r1,r2,r3
stx.w r1,r2,r3
! CHECK: sub r1,r2,r3 ! encoding: [0x00,0x1b,0x08,0x30]
! DIS: sub r1,r2,r3
sub r1,r2,r3
! CHECK: sub.l r1,r2,r3 ! encoding: [0x00,0x1a,0x08,0x30]
! DIS: sub.l r1,r2,r3
sub.l r1,r2,r3
! CHECK: swap.q r1,r2,r3 ! encoding: [0x20,0x13,0x08,0x30]
! DIS: swap.q r1,r2,r3
swap.q r1,r2,r3
! CHECK: synci ! encoding: [0x6f,0xf2,0xff,0xf0]
! DIS: synci
synci
! CHECK: synco ! encoding: [0x6f,0xf6,0xff,0xf0]
! DIS: synco
synco
! CHECK: trapa r7 ! encoding: [0x6c,0x71,0xff,0xf0]
! DIS: trapa r7
trapa r7
! CHECK: xor r1,r2,r3 ! encoding: [0x04,0x1d,0x08,0x30]
! DIS: xor r1,r2,r3
xor r1,r2,r3
! CHECK: xori r1,2,r3 ! encoding: [0xc4,0x1d,0x08,0x30]
! DIS: xori r1,2,r3
xori r1,2,r3
! The targets of pta are PC-relative. The field is the offset divided by 4.
! CHECK: pta/l .Ltmp1,tr1 ! encoding: [0xe8,0x00,0x02,0x10]
! DIS: pta/l 0x{{[0-9a-f]+}},tr1
1:	pta/l 2f,tr1
! CHECK: pta/u .Ltmp0,tr2 ! encoding: [0xe8,0x00,0x00,0x20]
! DIS-NEXT: pta/u 0x{{[0-9a-f]+}},tr2
	pta/u 1b,tr2
! CHECK: pta .Ltmp0,tr7 ! encoding: [0xe8,0x00,0x02,0x70]
! DIS-NEXT: pta/l 0x{{[0-9a-f]+}},tr7
	pta 1b,tr7
2:	nop
