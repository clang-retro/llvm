! RUN: llvm-mc -triple=sheb-unknown-elf -mcpu=sh5 -filetype=obj %s -o %t
! RUN: llvm-objdump -s -j .text %t | FileCheck %s
! RUN: llvm-readobj -h %t | FileCheck %s --check-prefix=FLAGS

! The SH-5 starts in SHcompact mode (the SH-4 instructions). ".mode SHmedia"
! goes to 4-byte alignment with SHcompact nops (0x0009), and then the
! instructions are 32-bit words. GNU as does not align: an SHmedia word must
! be on a 4-byte boundary, so LLVM does it.

! CHECK:      0000 00080009 00190830 6ff0fff0 69030009
! CHECK-NEXT: 0010 6ff0fff0

! FLAGS: Flags [ (0xA)

	clrt
	.mode SHmedia
	add r1,r2,r3
	nop
	.mode SHcompact
	mov r0,r9
	nop
	.mode SHmedia
	nop
