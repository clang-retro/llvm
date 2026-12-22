! RUN: not llvm-mc -triple=sheb-unknown-elf -mcpu=sh5 -mattr=+shmedia %s 2>&1 \
! RUN:   | FileCheck %s
! RUN: not llvm-mc -triple=sheb-unknown-elf -mcpu=sh4 %s 2>&1 \
! RUN:   | FileCheck %s --check-prefix=SH4

! The SHmedia operands must agree with GNU as 2.30.

! SH4: :[[@LINE+1]]:7: error: '.mode' needs an SH-5 CPU
.mode SHmedia
! CHECK: :[[@LINE+1]]:7: error: expected SHmedia or SHcompact
.mode thumb

! The immediate of addi is 10 bits, signed.
! CHECK: :[[@LINE+1]]:9: error: invalid operand for instruction
addi r1,512,r2
! CHECK: :[[@LINE+1]]:9: error: invalid operand for instruction
addi r1,-513,r2
! ld.l takes a multiple of 4.
! CHECK: :[[@LINE+1]]:9: error: invalid operand for instruction
ld.l r1,6,r2
! A register pair has an even number.
! CHECK: :[[@LINE+1]]:12: error: the register pair must be fp0 to fp62, even
fld.p r1,8,fp3
! There are 8 branch target registers.
! CHECK: :[[@LINE+1]]:11: error: invalid operand for instruction
beq r1,r2,tr8
! The SH-4 instructions are not SHmedia instructions.
! CHECK: :[[@LINE+1]]:7: error: an SHmedia instruction has no '@' operand
mov.l @r1,r2
! CHECK: :[[@LINE+1]]:8: error: invalid operand for instruction
getcon cr64,r1
! CHECK: :[[@LINE+1]]:1: error: invalid instruction
clrt
