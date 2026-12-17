# Encodings of the SH-4 instructions that the assembler accepts. The
# expected bytes come from GNU as 2.42 (sh4-linux-gnu) for the same text.
# RUN: llvm-mc -triple=sh4el-unknown-elf -mcpu=sh4 -show-encoding %s | FileCheck %s

stc sr,r0
# CHECK: encoding: [0x02,0x00]
bsrf r0
# CHECK: encoding: [0x03,0x00]
mul.l r0,r0
# CHECK: encoding: [0x07,0x00]
clrt
# CHECK: encoding: [0x08,0x00]
nop
# CHECK: encoding: [0x09,0x00]
sts mach,r0
# CHECK: encoding: [0x0a,0x00]
rts
# CHECK: encoding: [0x0b,0x00]
stc gbr,r0
# CHECK: encoding: [0x12,0x00]
sett
# CHECK: encoding: [0x18,0x00]
div0u
# CHECK: encoding: [0x19,0x00]
sts macl,r0
# CHECK: encoding: [0x1a,0x00]
sleep
# CHECK: encoding: [0x1b,0x00]
stc vbr,r0
# CHECK: encoding: [0x22,0x00]
braf r0
# CHECK: encoding: [0x23,0x00]
clrmac
# CHECK: encoding: [0x28,0x00]
movt r0
# CHECK: encoding: [0x29,0x00]
sts pr,r0
# CHECK: encoding: [0x2a,0x00]
rte
# CHECK: encoding: [0x2b,0x00]
stc ssr,r0
# CHECK: encoding: [0x32,0x00]
ldtlb
# CHECK: encoding: [0x38,0x00]
stc sgr,r0
# CHECK: encoding: [0x3a,0x00]
stc spc,r0
# CHECK: encoding: [0x42,0x00]
clrs
# CHECK: encoding: [0x48,0x00]
sets
# CHECK: encoding: [0x58,0x00]
sts fpul,r0
# CHECK: encoding: [0x5a,0x00]
sts fpscr,r0
# CHECK: encoding: [0x6a,0x00]
stc dbr,r0
# CHECK: encoding: [0xfa,0x00]
div0s r0,r0
# CHECK: encoding: [0x07,0x20]
tst r0,r0
# CHECK: encoding: [0x08,0x20]
and r0,r0
# CHECK: encoding: [0x09,0x20]
xor r0,r0
# CHECK: encoding: [0x0a,0x20]
or r0,r0
# CHECK: encoding: [0x0b,0x20]
xtrct r0,r0
# CHECK: encoding: [0x0d,0x20]
mulu.w r0,r0
# CHECK: encoding: [0x0e,0x20]
muls.w r0,r0
# CHECK: encoding: [0x0f,0x20]
div1 r0,r0
# CHECK: encoding: [0x04,0x30]
dmulu.l r0,r0
# CHECK: encoding: [0x05,0x30]
sub r0,r0
# CHECK: encoding: [0x08,0x30]
subc r0,r0
# CHECK: encoding: [0x0a,0x30]
subv r0,r0
# CHECK: encoding: [0x0b,0x30]
add r0,r0
# CHECK: encoding: [0x0c,0x30]
dmuls.l r0,r0
# CHECK: encoding: [0x0d,0x30]
addc r0,r0
# CHECK: encoding: [0x0e,0x30]
addv r0,r0
# CHECK: encoding: [0x0f,0x30]
shll r0
# CHECK: encoding: [0x00,0x40]
shlr r0
# CHECK: encoding: [0x01,0x40]
rotl r0
# CHECK: encoding: [0x04,0x40]
rotr r0
# CHECK: encoding: [0x05,0x40]
shll2 r0
# CHECK: encoding: [0x08,0x40]
shlr2 r0
# CHECK: encoding: [0x09,0x40]
lds r0,mach
# CHECK: encoding: [0x0a,0x40]
shad r0,r0
# CHECK: encoding: [0x0c,0x40]
shld r0,r0
# CHECK: encoding: [0x0d,0x40]
ldc r0,sr
# CHECK: encoding: [0x0e,0x40]
dt r0
# CHECK: encoding: [0x10,0x40]
shll8 r0
# CHECK: encoding: [0x18,0x40]
shlr8 r0
# CHECK: encoding: [0x19,0x40]
lds r0,macl
# CHECK: encoding: [0x1a,0x40]
ldc r0,gbr
# CHECK: encoding: [0x1e,0x40]
shal r0
# CHECK: encoding: [0x20,0x40]
shar r0
# CHECK: encoding: [0x21,0x40]
rotcl r0
# CHECK: encoding: [0x24,0x40]
rotcr r0
# CHECK: encoding: [0x25,0x40]
shll16 r0
# CHECK: encoding: [0x28,0x40]
shlr16 r0
# CHECK: encoding: [0x29,0x40]
lds r0,pr
# CHECK: encoding: [0x2a,0x40]
ldc r0,vbr
# CHECK: encoding: [0x2e,0x40]
ldc r0,ssr
# CHECK: encoding: [0x3e,0x40]
ldc r0,spc
# CHECK: encoding: [0x4e,0x40]
lds r0,fpul
# CHECK: encoding: [0x5a,0x40]
lds r0,fpscr
# CHECK: encoding: [0x6a,0x40]
ldc r0,dbr
# CHECK: encoding: [0xfa,0x40]
mov r0,r0
# CHECK: encoding: [0x03,0x60]
not r0,r0
# CHECK: encoding: [0x07,0x60]
swap.b r0,r0
# CHECK: encoding: [0x08,0x60]
swap.w r0,r0
# CHECK: encoding: [0x09,0x60]
negc r0,r0
# CHECK: encoding: [0x0a,0x60]
neg r0,r0
# CHECK: encoding: [0x0b,0x60]
extu.b r0,r0
# CHECK: encoding: [0x0c,0x60]
extu.w r0,r0
# CHECK: encoding: [0x0d,0x60]
exts.b r0,r0
# CHECK: encoding: [0x0e,0x60]
exts.w r0,r0
# CHECK: encoding: [0x0f,0x60]
add #0,r0
# CHECK: encoding: [0x00,0x70]
trapa #0
# CHECK: encoding: [0x00,0xc3]
tst #0,r0
# CHECK: encoding: [0x00,0xc8]
and #0,r0
# CHECK: encoding: [0x00,0xc9]
xor #0,r0
# CHECK: encoding: [0x00,0xca]
or #0,r0
# CHECK: encoding: [0x00,0xcb]
mov #0,r0
# CHECK: encoding: [0x00,0xe0]
fadd fr0,fr0
# CHECK: encoding: [0x00,0xf0]
fsub fr0,fr0
# CHECK: encoding: [0x01,0xf0]
fmul fr0,fr0
# CHECK: encoding: [0x02,0xf0]
fdiv fr0,fr0
# CHECK: encoding: [0x03,0xf0]
fmov fr0,fr0
# CHECK: encoding: [0x0c,0xf0]
fsts fpul,fr0
# CHECK: encoding: [0x0d,0xf0]
fmac fr0,fr0,fr0
# CHECK: encoding: [0x0e,0xf0]
flds fr0,fpul
# CHECK: encoding: [0x1d,0xf0]
float fpul,fr0
# CHECK: encoding: [0x2d,0xf0]
ftrc fr0,fpul
# CHECK: encoding: [0x3d,0xf0]
fneg fr0
# CHECK: encoding: [0x4d,0xf0]
fabs fr0
# CHECK: encoding: [0x5d,0xf0]
fsqrt fr0
# CHECK: encoding: [0x6d,0xf0]
fsrra fr0
# CHECK: encoding: [0x7d,0xf0]
fldi0 fr0
# CHECK: encoding: [0x8d,0xf0]
fldi1 fr0
# CHECK: encoding: [0x9d,0xf0]
fipr fv0,fv0
# CHECK: encoding: [0xed,0xf0]
fsca fpul,dr0
# CHECK: encoding: [0xfd,0xf0]
ftrv xmtrx,fv0
# CHECK: encoding: [0xfd,0xf1]
fschg
# CHECK: encoding: [0xfd,0xf3]
frchg
# CHECK: encoding: [0xfd,0xfb]
