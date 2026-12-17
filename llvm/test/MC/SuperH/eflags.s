! RUN: llvm-mc -triple=sh4el-unknown-elf -mcpu=sh1 -filetype=obj %s -o - \
! RUN:   | llvm-readobj -h - | FileCheck --check-prefix=SH1 %s
! RUN: llvm-mc -triple=sh4el-unknown-elf -mcpu=sh2e -filetype=obj %s -o - \
! RUN:   | llvm-readobj -h - | FileCheck --check-prefix=SH2E %s
! RUN: llvm-mc -triple=sheb-unknown-elf -mcpu=sh2a -filetype=obj %s -o - \
! RUN:   | llvm-readobj -h - | FileCheck --check-prefix=SH2A %s
! RUN: llvm-mc -triple=sheb-unknown-elf -mcpu=sh2a-nofpu -filetype=obj %s \
! RUN:   -o - | llvm-readobj -h - | FileCheck --check-prefix=SH2ANOFPU %s
! RUN: llvm-mc -triple=sh4el-unknown-elf -mcpu=sh3 -filetype=obj %s -o - \
! RUN:   | llvm-readobj -h - | FileCheck --check-prefix=SH3 %s
! RUN: llvm-mc -triple=sh4el-unknown-elf -mcpu=sh4 -filetype=obj %s -o - \
! RUN:   | llvm-readobj -h - | FileCheck --check-prefix=SH4 %s
! RUN: llvm-mc -triple=sh4el-unknown-elf -mcpu=sh4-nofpu -filetype=obj %s \
! RUN:   -o - | llvm-readobj -h - | FileCheck --check-prefix=SH4NOFPU %s
! RUN: llvm-mc -triple=sh4el-unknown-elf -mcpu=sh4a -filetype=obj %s -o - \
! RUN:   | llvm-readobj -h - | FileCheck --check-prefix=SH4A %s

! e_flags gives the CPU, as GNU as sets it with --isa.

! SH1: Flags [ (0x1)
! SH2E: Flags [ (0xB)
! SH2A: Flags [ (0xD)
! SH2ANOFPU: Flags [ (0x13)
! SH3: Flags [ (0x3)
! SH4: Flags [ (0x9)
! SH4NOFPU: Flags [ (0x10)
! SH4A: Flags [ (0xC)
	nop
