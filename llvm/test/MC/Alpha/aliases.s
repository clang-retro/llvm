## Test the assembler aliases and the register names. The printer uses the
## alias names where one matches.

# RUN: llvm-mc -triple=alpha-pc-windows-gnu -show-encoding %s | FileCheck %s

# CHECK: nop # encoding: [0x1f,0x04,0xff,0x47]
nop
# CHECK: unop # encoding: [0x00,0x00,0xfe,0x2f]
unop
# CHECK: fnop # encoding: [0x1f,0x04,0xff,0x5f]
fnop
# CHECK: mov zero, v0 # encoding: [0x00,0x04,0xff,0x47]
clr v0
# CHECK: mov t0, t1 # encoding: [0x02,0x04,0xe1,0x47]
mov t0, t1
# CHECK: mov 42, t1 # encoding: [0x02,0x54,0xe5,0x47]
mov 42, t1
# CHECK: not t0, t1 # encoding: [0x02,0x05,0xe1,0x47]
not t0, t1
# CHECK: negl t0, t1 # encoding: [0x22,0x01,0xe1,0x43]
negl t0, t1
# CHECK: negq t0, t1 # encoding: [0x22,0x05,0xe1,0x43]
negq t0, t1
# CHECK: sextl t0, t1 # encoding: [0x02,0x00,0xe1,0x43]
sextl t0, t1
# CHECK: fmov f1, f2 # encoding: [0x02,0x04,0x21,0x5c]
fmov f1, f2
# CHECK: fneg f1, f2 # encoding: [0x22,0x04,0x21,0x5c]
fneg f1, f2
# CHECK: fabs f1, f2 # encoding: [0x02,0x04,0xe1,0x5f]
fabs f1, f2
# CHECK: fmov f31, f2 # encoding: [0x02,0x04,0xff,0x5f]
fclr f2
# CHECK: ret # encoding: [0x01,0x80,0xfa,0x6b]
ret
# CHECK: ret zero, (t0), 1 # encoding: [0x01,0x80,0xe1,0x6b]
ret (t0)
# CHECK: jsr ra, (t12), 0 # encoding: [0x00,0x40,0x5b,0x6b]
jsr ra, (pv)
# CHECK: jmp zero, (t0), 0 # encoding: [0x00,0x00,0xe1,0x6b]
jmp (t0)
# CHECK: mf_fpcr f1, f1, f1 # encoding: [0xa1,0x04,0x21,0x5c]
mf_fpcr f1
# CHECK: mt_fpcr f1, f1, f1 # encoding: [0x81,0x04,0x21,0x5c]
mt_fpcr f1

## Register names: "$N", "$fN", "rN", the software names, "pv" and "s6".
## Mnemonics and register names are not case-sensitive.
# CHECK: addq v0, t0, zero # encoding: [0x1f,0x04,0x01,0x40]
addq $0, $1, $31
# CHECK: addq fp, t12, at # encoding: [0x1c,0x04,0xfb,0x41]
addq s6, pv, $28
# CHECK: addq gp, sp, ra # encoding: [0x1a,0x04,0xbe,0x43]
addq r29, r30, r26
# CHECK: addt f0, f31, f10 # encoding: [0x0a,0x14,0x1f,0x58]
addt $f0, $f31, f10
# CHECK: addq t0, t1, t2 # encoding: [0x03,0x04,0x22,0x40]
ADDQ T0, T1, T2
