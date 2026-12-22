! RUN: llvm-mc -triple=sheb-unknown-elf -mcpu=sh5 -mattr=+shmedia -filetype=obj \
! RUN:   %s -o %t
! RUN: llvm-readobj -r -S --symbols %t | FileCheck %s --check-prefix=OBJ
! RUN: llvm-objdump -d --mattr=+shmedia --no-show-raw-insn -j .text %t \
! RUN:   | FileCheck %s --check-prefix=DIS
! RUN: llvm-objdump -s -j .data -j .cranges %t | FileCheck %s --check-prefix=DATA
! RUN: llvm-mc -triple=sh-unknown-elf -mcpu=sh5 -mattr=+shmedia -filetype=obj \
! RUN:   %s -o %t.le
! RUN: llvm-readobj -r -S --symbols %t.le | FileCheck %s --check-prefix=OBJ
! RUN: llvm-objdump -d --mattr=+shmedia --no-show-raw-insn -j .text %t.le \
! RUN:   | FileCheck %s --check-prefix=DIS

! The SHmedia symbols, relocations, expansions and code ranges. The object
! agrees with GNU as 2.30 (--isa=shmedia --abi=32): the same contents, the
! same relocations, the same symbol flags and the same .cranges section.

! A section with SHcompact and SHmedia code has the flag
! SHF_SH5_ISA32_MIXED and .cranges entries. A section with only SHmedia code
! has the flag SHF_SH5_ISA32.
! OBJ:      Name: .text
! OBJ:      Flags [ (0x20000006)
! OBJ:      Name: .text.other
! OBJ:      Flags [ (0x40000006)
! OBJ:      Name: .cranges
! OBJ-NEXT: Type: SHT_PROGBITS
! OBJ-NEXT: Flags [ (0x1)

! A local label gets 1 added (.text + 0xB5 is "local"); a global label
! does not.
! OBJ-LABEL: Section ({{.*}}) .rela.text {
! OBJ-NEXT:    0x28 R_SH_IMM_MEDLOW16 f 0x0
! OBJ-NEXT:    0x2C R_SH_IMM_LOW16 f 0x0
! OBJ-NEXT:    0x30 R_SH_IMM_MEDLOW16 .text 0xB5
! OBJ-NEXT:    0x34 R_SH_IMM_LOW16 .text 0xB5
! OBJ-NEXT:    0x38 R_SH_IMM_MEDLOW16 ext 0xC
! OBJ-NEXT:    0x3C R_SH_IMM_LOW16 ext 0xC
! OBJ-NEXT:    0x48 R_SH_IMM_MEDLOW16 .text 0x0
! OBJ-NEXT:    0x4C R_SH_IMM_LOW16 .text 0x0
! OBJ-NEXT:    0x50 R_SH_IMM_MEDLOW16 ext 0x0
! OBJ-NEXT:    0x54 R_SH_IMM_LOW16 ext 0x0
! OBJ-NEXT:    0x58 R_SH_IMM_HI16 .text 0xB5
! OBJ-NEXT:    0x5C R_SH_IMM_MEDHI16_PCREL ext 0xFFFFFFFF
! OBJ-NEXT:    0x60 R_SH_IMMU16 .text 0xB5
! OBJ-NEXT:    0x6C R_SH_IMM_MEDLOW16_PCREL f 0xFFFFFFF8
! OBJ-NEXT:    0x70 R_SH_IMM_LOW16_PCREL f 0xFFFFFFFC
! OBJ-NEXT:    0x78 R_SH_IMM_MEDLOW16_PCREL ext 0xFFFFFFF8
! OBJ-NEXT:    0x7C R_SH_IMM_LOW16_PCREL ext 0xFFFFFFFC
! OBJ-NEXT:    0x88 R_SH_IMM_MEDLOW16_PCREL ext 0xFFFFFFF8
! OBJ-NEXT:    0x8C R_SH_IMM_LOW16_PCREL ext 0xFFFFFFFC
! OBJ-NEXT:    0x94 R_SH_IMM_MEDLOW16_PCREL .text.other 0xFFFFFFF9
! OBJ-NEXT:    0x98 R_SH_IMM_LOW16_PCREL .text.other 0xFFFFFFFD
! OBJ-NEXT:    0xA4 R_SH_IMM_MEDLOW16_PCREL far 0xFFFFFFF8
! OBJ-NEXT:    0xA8 R_SH_IMM_LOW16_PCREL far 0xFFFFFFFC
! OBJ-NEXT:  }
! OBJ-NEXT:  Section ({{.*}}) .rela.data {
! OBJ-NEXT:    0x0 R_SH_DIR32 f 0x0
! OBJ-NEXT:    0x4 R_SH_DIR32 .text 0x0
! OBJ-NEXT:    0x8 R_SH_DIR32 .text 0x0
! OBJ-NEXT:    0xC R_SH_DIR32 .text 0x0
! OBJ-NEXT:    0x10 R_SH_DIR32 .text.other 0x0
! OBJ-NEXT:    0x14 R_SH_DIR32 far 0x0
! OBJ-NEXT:    0x18 R_SH_DIR32 ext 0x0
! OBJ-NEXT:  }
! OBJ-NEXT:  Section ({{.*}}) .rela.cranges {
! OBJ-NEXT:    0x0 R_SH_DIR32 .text 0x0
! OBJ-NEXT:    0xA R_SH_DIR32 .text 0x0
! OBJ-NEXT:  }

! The SHmedia labels have STO_SH5_ISA32; the SHcompact label and the data
! label do not (as with GNU as).
! RUN: llvm-readelf -s %t | FileCheck %s --check-prefix=SYM
! SYM-DAG: NOTYPE  LOCAL  DEFAULT 2 cfunc
! SYM-DAG: GLOBAL DEFAULT UND ext
! SYM-DAG: NOTYPE  LOCAL  DEFAULT [<other: 0x4>] 2 local
! SYM-DAG: NOTYPE  LOCAL  DEFAULT [<other: 0x4>] 4 other
! SYM-DAG: NOTYPE  GLOBAL DEFAULT [<other: 0x4>] 2 f
! SYM-DAG: NOTYPE  GLOBAL DEFAULT [<other: 0x4>] 4 far
! SYM-DAG: NOTYPE  LOCAL  DEFAULT {{[0-9]+}} table

! The data has 1 added for the local SHmedia labels (0xb5, 0xb9). The
! .cranges entries: SHcompact code from 0 to 8, SHmedia code from 8 to 0xbc.
! DATA:      Contents of section .data:
! DATA-NEXT:  0000 00000000 000000b5 000000b9 00000000
! DATA-NEXT:  0010 00000001 00000000 00000000 000000ac
! DATA-NEXT: Contents of section .cranges:
! DATA-NEXT:  0000 00000000 00000008 00020000 00080000
! DATA-NEXT:  0010 00b40003

! DIS:      <f>:
! DIS-NEXT: movi 1,r1
! DIS-NEXT: shori 9029,r1
! DIS-NEXT: movi -32768,r2
! DIS-NEXT: movi 32767,r3
! DIS-NEXT: movi 0,r4
! DIS-NEXT: shori 32768,r4
! DIS-NEXT: movi -1,r5
! DIS-NEXT: shori 65535,r5
! DIS-NEXT: movi 0,r6
! DIS-NEXT: shori 0,r6
! DIS-NEXT: movi 0,r7
! DIS-NEXT: shori 0,r7
! DIS-NEXT: movi 0,r8
! DIS-NEXT: shori 0,r8
! A difference of labels gets movi and shori, as in GNU as.
! DIS-NEXT: movi 0,r9
! DIS-NEXT: shori 172,r9
! DIS-NEXT: movi 0,r10
! DIS-NEXT: shori 0,r10
! DIS-NEXT: movi 0,r11
! DIS-NEXT: shori 0,r11
! DIS-NEXT: movi 0,r12
! DIS-NEXT: movi 0,r13
! DIS-NEXT: shori 0,r14
! A symbol set to a small constant gives one movi.
! DIS-NEXT: movi 1234,r15
! pta to a local label in the same section is one instruction. To a
! global label or to another section, it is movi, shori and ptrel with r25.
! DIS-NEXT: pta/l 0xb4,tr0
! DIS-NEXT: movi 0,r25
! DIS-NEXT: shori 0,r25
! DIS-NEXT: ptrel/u r25,tr1
! DIS-NEXT: movi 0,r25
! DIS-NEXT: shori 0,r25
! DIS-NEXT: ptrel/l r25,tr2
! DIS-NEXT: ptb/l 0x0,tr3
! DIS-NEXT: movi 0,r25
! DIS-NEXT: shori 0,r25
! DIS-NEXT: ptrel/u r25,tr4
! DIS-NEXT: movi 0,r25
! DIS-NEXT: shori 0,r25
! DIS-NEXT: ptrel/l r25,tr5
! DIS-NEXT: pta/u 0xb8,tr6
! DIS-NEXT: movi 0,r25
! DIS-NEXT: shori 0,r25
! DIS-NEXT: ptrel/l r25,tr7
! DIS-NEXT: blink tr0,r63

	.mode SHcompact
cfunc:	nop
	rts
	nop
	.align 2
	.mode SHmedia
	.globl f
f:	movi 0x12345,r1
	movi -32768,r2
	movi 32767,r3
	movi 32768,r4
	movi 0xffffffff,r5
	movi f,r6
	movi local,r7
	movi ext+12,r8
	movi local-f,r9
	movi cfunc,r10
	movi (ext >> 16) & 65535,r11
	shori ext & 65535,r11
	movi (local >> 48) & 65535,r12
	movi ((ext - .) >> 32) & 65535,r13
	shori local,r14
	movi abs,r15
	pta local,tr0
	pta/u f,tr1
	pta ext,tr2
	ptb cfunc,tr3
	ptb/u ext,tr4
	pt other,tr5
	pt/u 1f,tr6
	pta far,tr7
	blink tr0,r63
local:	nop
1:	nop
	.set abs, 1234
	.section .text.other,"ax"
other:	nop
	.globl far
far:	nop
	.data
table:	.long f, local, 1b, cfunc, other, far, ext
	.long local-f
