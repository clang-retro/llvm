! RUN: llvm-mc -triple=sh4el-unknown-elf -filetype=obj %s -o %t.o
! RUN: llvm-readobj -r %t.o | FileCheck %s --check-prefix=RELOC
! RUN: llvm-objdump -s -j .text %t.o | FileCheck %s --check-prefix=DATA
! RUN: llvm-mc -triple=sh4eb-unknown-elf -filetype=obj %s -o %t.eb.o
! RUN: llvm-objdump -s -j .text %t.eb.o | FileCheck %s --check-prefix=DATA-EB

! GNU ld reads the addend of DIR32, REL32, GOT32, PLT32, GOTOFF, GOTPC and
! the TLS relocations from the relocated field. It ignores r_addend. Thus
! the assembler writes the addend in the field and sets r_addend to 0, as
! GNU as does.

	.text
	.long	ext1+8
	.long	ext2@GOTOFF+0x10
	.long	ext3+4-.

! RELOC:      0x0 R_SH_DIR32 ext1 0x0
! RELOC-NEXT: 0x4 R_SH_GOTOFF ext2 0x0
! RELOC-NEXT: 0x8 R_SH_REL32 ext3 0x0

! DATA:    0000 08000000 10000000 04000000
! DATA-EB: 0000 00000008 00000010 00000004
