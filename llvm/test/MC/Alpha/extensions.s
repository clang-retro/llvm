## Test the encoding of the BWX, CIX, FIX and MAX extensions.

# RUN: llvm-mc -triple=alpha-pc-windows-gnu -mcpu=ev67 -show-encoding %s \
# RUN:   | FileCheck %s
# RUN: llvm-mc -triple=alpha-pc-windows-gnu \
# RUN:   -mattr=+bwx,+cix,+fix,+max -show-encoding %s | FileCheck %s
# RUN: not llvm-mc -triple=alpha-pc-windows-gnu %s 2>&1 \
# RUN:   | FileCheck %s --check-prefix=NOEXT

# NOEXT: error: instruction requires: bwx
# NOEXT: error: instruction requires: cix
# NOEXT: error: instruction requires: max
# NOEXT: error: instruction requires: fix

# CHECK: ldbu t0, 1(a0) # encoding: [0x01,0x00,0x30,0x28]
ldbu t0, 1(a0)
# CHECK: ldwu t0, 2(a0) # encoding: [0x02,0x00,0x30,0x30]
ldwu t0, 2(a0)
# CHECK: stb t0, 1(a0) # encoding: [0x01,0x00,0x30,0x38]
stb t0, 1(a0)
# CHECK: stw t0, 2(a0) # encoding: [0x02,0x00,0x30,0x34]
stw t0, 2(a0)
# CHECK: sextb t0, t1 # encoding: [0x02,0x00,0xe1,0x73]
sextb t0, t1
# CHECK: sextw t0, t1 # encoding: [0x22,0x00,0xe1,0x73]
sextw t0, t1
# CHECK: ctpop t0, t1 # encoding: [0x02,0x06,0xe1,0x73]
ctpop t0, t1
# CHECK: ctlz t0, t1 # encoding: [0x42,0x06,0xe1,0x73]
ctlz t0, t1
# CHECK: cttz t0, t1 # encoding: [0x62,0x06,0xe1,0x73]
cttz t0, t1
# CHECK: perr t0, t1, t2 # encoding: [0x23,0x06,0x22,0x70]
perr t0, t1, t2
# CHECK: unpkbw t0, t1 # encoding: [0x82,0x06,0xe1,0x73]
unpkbw t0, t1
# CHECK: unpkbl t0, t1 # encoding: [0xa2,0x06,0xe1,0x73]
unpkbl t0, t1
# CHECK: pkwb t0, t1 # encoding: [0xc2,0x06,0xe1,0x73]
pkwb t0, t1
# CHECK: pklb t0, t1 # encoding: [0xe2,0x06,0xe1,0x73]
pklb t0, t1
# CHECK: minsb8 t0, t1, t2 # encoding: [0x03,0x07,0x22,0x70]
minsb8 t0, t1, t2
# CHECK: minsw4 t0, t1, t2 # encoding: [0x23,0x07,0x22,0x70]
minsw4 t0, t1, t2
# CHECK: minub8 t0, t1, t2 # encoding: [0x43,0x07,0x22,0x70]
minub8 t0, t1, t2
# CHECK: minuw4 t0, t1, t2 # encoding: [0x63,0x07,0x22,0x70]
minuw4 t0, t1, t2
# CHECK: maxub8 t0, t1, t2 # encoding: [0x83,0x07,0x22,0x70]
maxub8 t0, t1, t2
# CHECK: maxuw4 t0, t1, t2 # encoding: [0xa3,0x07,0x22,0x70]
maxuw4 t0, t1, t2
# CHECK: maxsb8 t0, t1, t2 # encoding: [0xc3,0x07,0x22,0x70]
maxsb8 t0, t1, t2
# CHECK: maxsw4 t0, t1, t2 # encoding: [0xe3,0x07,0x22,0x70]
maxsw4 t0, t1, t2
# CHECK: sqrts f2, f3 # encoding: [0x63,0x11,0xe2,0x53]
sqrts f2, f3
# CHECK: sqrts/su f2, f3 # encoding: [0x63,0xb1,0xe2,0x53]
sqrts/su f2, f3
# CHECK: sqrtt f2, f3 # encoding: [0x63,0x15,0xe2,0x53]
sqrtt f2, f3
# CHECK: sqrtt/su f2, f3 # encoding: [0x63,0xb5,0xe2,0x53]
sqrtt/su f2, f3
# CHECK: itofs t0, f3 # encoding: [0x83,0x00,0x3f,0x50]
itofs t0, f3
# CHECK: itoft t0, f3 # encoding: [0x83,0x04,0x3f,0x50]
itoft t0, f3
# CHECK: ftoit f3, t0 # encoding: [0x01,0x0e,0x7f,0x70]
ftoit f3, t0
# CHECK: ftois f3, t0 # encoding: [0x01,0x0f,0x7f,0x70]
ftois f3, t0
