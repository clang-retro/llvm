! RUN: llvm-mc -triple=sheb-unknown-elf -mcpu=sh5 -mattr=+shmedia -filetype=obj %s -o %t
! RUN: llvm-readelf -s %t | FileCheck %s

! An SHmedia code label has STO_SH5_ISA32 (st_other 4), so that the linker
! sets bit 0 of its address. An alias of the label gets the mark too, as
! GNU as does: a call through the alias then runs the code in SHmedia mode.
! An alias of an alias gets the mark, and an alias of an SHcompact label or
! of data does not.

! CHECK-DAG: LOCAL  DEFAULT [<other: 0x4>] {{.*}} f{{$}}
! CHECK-DAG: GLOBAL DEFAULT [<other: 0x4>] {{.*}} g{{$}}
! CHECK-DAG: GLOBAL DEFAULT [<other: 0x4>] {{.*}} h{{$}}
! CHECK-DAG: GLOBAL DEFAULT 2 c2{{$}}
! CHECK-DAG: GLOBAL DEFAULT 3 d2{{$}}

	.mode	SHcompact
	.text
c:
	nop
	.set	c2, c
	.global	c2

	.mode	SHmedia
f:
	nop
	.set	h, g
	.set	g, f
	.global	g
	.global	h

	.data
d:
	.long	0
	.set	d2, d
	.global	d2
