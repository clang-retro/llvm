! RUN: llvm-mc -triple=sh4el-unknown-elf -filetype=obj %s -o %t.o
! RUN: llvm-readobj -r %t.o | FileCheck %s

! The data relocations and the specifiers. They are the GNU as 2.42
! relocations.

	.text
	.long	ext1
	.long	ext2@GOT
	.long	ext3@GOTOFF
	.long	ext4@PLT
	.long	_GLOBAL_OFFSET_TABLE_
	.long	ext5@TLSGD
	.long	ext6@TLSLDM
	.long	ext7@DTPOFF
	.long	ext8@GOTTPOFF
	.long	ext9@TPOFF
	.long	ext10-.

! CHECK:      Section ({{.*}}) .rela.text {
! CHECK-NEXT:   0x0 R_SH_DIR32 ext1 0x0
! CHECK-NEXT:   0x4 R_SH_GOT32 ext2 0x0
! CHECK-NEXT:   0x8 R_SH_GOTOFF ext3 0x0
! CHECK-NEXT:   0xC R_SH_PLT32 ext4 0x0
! CHECK-NEXT:   0x10 R_SH_GOTPC _GLOBAL_OFFSET_TABLE_ 0x0
! CHECK-NEXT:   0x14 R_SH_TLS_GD_32 ext5 0x0
! CHECK-NEXT:   0x18 R_SH_TLS_LD_32 ext6 0x0
! CHECK-NEXT:   0x1C R_SH_TLS_LDO_32 ext7 0x0
! CHECK-NEXT:   0x20 R_SH_TLS_IE_32 ext8 0x0
! CHECK-NEXT:   0x24 R_SH_TLS_LE_32 ext9 0x0
! CHECK-NEXT:   0x28 R_SH_REL32 ext10 0x0
! CHECK-NEXT: }
