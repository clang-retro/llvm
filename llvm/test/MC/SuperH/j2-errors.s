! RUN: not llvm-mc -triple=sheb-unknown-elf -mcpu=j2 %s 2>&1 | FileCheck %s

! The J2 does not have pref or the SH-3 system instructions. cas.l needs
! r0 as the address register.

! CHECK: :[[@LINE+1]]:1: error: instruction requires: pref
pref @r1
! CHECK: :[[@LINE+1]]:1: error: instruction requires: sh3
ldtlb
! CHECK: :[[@LINE+1]]:{{[0-9]+}}: error:
cas.l r1,r2,@r3
