! RUN: llvm-mc -triple=sheb-unknown-elf -mcpu=j2 -show-encoding %s \
! RUN:   | FileCheck %s
! RUN: not llvm-mc -triple=sheb-unknown-elf -mcpu=sh2 %s 2>&1 \
! RUN:   | FileCheck %s --check-prefix=SH2
! RUN: not llvm-mc -triple=sheb-unknown-elf -mcpu=sh4a %s 2>&1 \
! RUN:   | FileCheck %s --check-prefix=SH4A

! The J-core J2 has the SH-2 instructions, shad and shld, and cas.l. The
! bytes agree with GNU as with the J2 patch of binutils.

! CHECK: cas.l r1,r2,@r0 ! encoding: [0x22,0x13]
! SH2: :[[@LINE+2]]:1: error: instruction requires: j2
! SH4A: :[[@LINE+1]]:1: error: instruction requires: j2
cas.l r1,r2,@r0
! CHECK: cas.l r15,r0,@r0 ! encoding: [0x20,0xf3]
cas.l r15,r0,@r0
! CHECK: shad r3,r4 ! encoding: [0x44,0x3c]
! SH2: :[[@LINE+1]]:1: error: instruction requires: dyn-shift
shad r3,r4
! CHECK: shld r5,r6 ! encoding: [0x46,0x5d]
shld r5,r6
