# The unwind directives give .IA_64.unwind and .IA_64.unwind_info sections
# with the same bytes and relocations as GNU as 2.45 (checked with
# 'readelf -u'). The explicit bundles make the code of both assemblers the
# same.
# RUN: llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj %s -o %t.o
# RUN: llvm-readelf -SW -sW -gW -x .IA_64.unwind_info \
# RUN:   -x .IA_64.unwind_info.text.c %t.o | FileCheck %s
# RUN: llvm-readobj -r %t.o | FileCheck %s --check-prefix=RELOC

# The table is linked to its text section (sh_link and sh_info).
# CHECK:      .text             PROGBITS {{.*}} AX  0   0 16
# CHECK-NEXT: .IA_64.unwind_info PROGBITS {{.*}} A  0   0  8
# CHECK-NEXT: .IA_64.unwind     IA_64_UNWIND {{.*}} 000060 00  AL  2   2  8
# CHECK:      [ 7] .text.c           PROGBITS {{.*}} AXG  0   0 16
# CHECK-NEXT: .IA_64.unwind_info.text.c PROGBITS {{.*}} AG  0   0  8
# CHECK-NEXT: .IA_64.unwind.text.c IA_64_UNWIND {{.*}} 000018 00 ALG  7   7  8

# .proc makes a function; .endp gives its size.
# CHECK:      0000000000000000    64 FUNC    LOCAL  DEFAULT     2 a
# CHECK:      0000000000000040    64 FUNC    LOCAL  DEFAULT     2 n
# CHECK:      0000000000000080   384 FUNC    LOCAL  DEFAULT     2 big
# CHECK:      0000000000000200    16 FUNC    LOCAL  DEFAULT     2 plain
# CHECK:      0000000000000210    16 FUNC    LOCAL  DEFAULT     2 start
# CHECK:      0000000000000000    16 FUNC    LOCAL  DEFAULT     7 c

# Each block: the header (version 1, length in 8-byte words), then the
# descriptors, padded with zeros.
# a: R1 prologue rlen 7; P7/P3 pairs for ar.pfs, pr, ar.lc, ar.unat, ar.fpsr
#    and rp; P7 mem_stack_f size 1024/16; R1 body rlen 5; B4 label_state 40;
#    B4 copy_state 40; B2 epilogue t 2.
# CHECK:      0x00000000 05000000 00000100 07e600b1 21e801b1
# CHECK-NEXT: 0x00000010 a2ea02b2 a3ec03b2 24ee04b5 25e405b0
# CHECK-NEXT: 0x00000020 a6e00640 25f028f8 28c00200 00000000
# n: two prologue regions; B2 epilogue with ecount 1.
# CHECK-NEXT: 0x00000030 03000000 00000100 02e600b1 21e00101
# CHECK-NEXT: 0x00000040 2202e401 b0a226c1 02000000 00000000
# big: R3 prologue and R3 body, rlen 36.
# CHECK-NEXT: 0x00000050 01000000 00000100 6024e600 b1216124
# start: an empty prologue region (rlen 0).
# CHECK-NEXT: 0x00000060 01000000 00000100 00e400b0 80230000
# CHECK:      0x00000000 01000000 00000100 01e600b1 21220000

# The unwind sections of a function in a COMDAT group are in the group.
# CHECK:      COMDAT group section [    6] `.group' [c] contains 4 sections:
# CHECK:      .text.c
# CHECK-NEXT: .IA_64.unwind_info.text.c
# CHECK-NEXT: .IA_64.unwind.text.c
# CHECK-NEXT: .rela.IA_64.unwind.text.c


# Each entry: start, end and information block, relative to the segment.
# 'plain' has no entry.
# RELOC:      Section ({{[0-9]+}}) .rela.IA_64.unwind {
# RELOC-NEXT:   0x0 R_IA64_SEGREL64LSB .text 0x0
# RELOC-NEXT:   0x8 R_IA64_SEGREL64LSB .text 0x40
# RELOC-NEXT:   0x10 R_IA64_SEGREL64LSB .IA_64.unwind_info 0x0
# RELOC-NEXT:   0x18 R_IA64_SEGREL64LSB .text 0x40
# RELOC-NEXT:   0x20 R_IA64_SEGREL64LSB .text 0x80
# RELOC-NEXT:   0x28 R_IA64_SEGREL64LSB .IA_64.unwind_info 0x30
# RELOC-NEXT:   0x30 R_IA64_SEGREL64LSB .text 0x80
# RELOC-NEXT:   0x38 R_IA64_SEGREL64LSB .text 0x200
# RELOC-NEXT:   0x40 R_IA64_SEGREL64LSB .IA_64.unwind_info 0x50
# RELOC-NEXT:   0x48 R_IA64_SEGREL64LSB .text 0x210
# RELOC-NEXT:   0x50 R_IA64_SEGREL64LSB .text 0x220
# RELOC-NEXT:   0x58 R_IA64_SEGREL64LSB .IA_64.unwind_info 0x60
# RELOC-NEXT: }
# RELOC-NEXT: Section ({{[0-9]+}}) .rela.IA_64.unwind.text.c {
# RELOC-NEXT:   0x0 R_IA64_SEGREL64LSB .text.c 0x0
# RELOC-NEXT:   0x8 R_IA64_SEGREL64LSB .text.c 0x10
# RELOC-NEXT:   0x10 R_IA64_SEGREL64LSB .IA_64.unwind_info.text.c 0x0
# RELOC-NEXT: }

	.text
# A frame with every saved register that this assembler supports, a label
# above 31 (B4 descriptors), and a nested prologue with an epilogue count.
	.proc a#
a#:
	.prologue
	.save ar.pfs, r33
	alloc r33 = ar.pfs,0,8,0,0
	.save pr, r34
	mov r34 = pr
	.save ar.lc, r35
	mov r35 = ar.lc
	;;
	.save ar.unat, r36
	mov r36 = ar.unat
	.save ar.fpsr, r37
	mov r37 = ar.fpsr
	.save rp, loc6
	mov loc6 = rp
	.fframe 1024
	adds r12 = -1024, r12
	;;
	.body
	.label_state 40
	nop.m 0
	nop.i 0
	;;
	.copy_state 40
	.restore sp
	{ .mib
	adds r12 = 1024, r12
	nop.i 0
	br.ret.sptk.many rp ;;
	}
	.endp a#

	.proc n#
n#:
	.prologue
	.save ar.pfs, r33
	alloc r33 = ar.pfs,0,8,0,0
	.fframe 16
	adds r12 = -16, r12
	;;
	.body
	nop.m 0
	;;
	.prologue
	.save rp, r34
	mov r34 = rp
	;;
	.body
	nop.m 0
	;;
	.restore sp, 1
	{ .mib
	adds r12 = 16, r12
	nop.i 0
	br.ret.sptk.many rp ;;
	}
	.endp n#

# Regions of 32 slots or more use the R3 format.
	.proc big#
big#:
	.prologue
	.save ar.pfs, r33
	alloc r33 = ar.pfs,0,3,0,0
	.rept 11
	{ .mii
	add r3 = r3, r3
	nop.i 0
	nop.i 0 ;;
	}
	.endr
	.body
	.rept 11
	{ .mii
	add r3 = r3, r3
	nop.i 0
	nop.i 0 ;;
	}
	.endr
	br.ret.sptk.many rp
	.endp big#

# A procedure without unwind directives gets no table entry.
	.proc plain#
plain#:
	br.ret.sptk.many rp
	.endp plain#

# The outermost frame of crt0: an empty prologue region.
	.proc start#
start#:
	.prologue
	.save rp, r0
	.body
	nop.m 0
	br.ret.sptk.many rp
	.endp start#

# A function in a COMDAT group: its unwind sections are in the group.
	.section .text.c,"axG",@progbits,c#,comdat
	.proc c#
c#:
	.prologue
	.save ar.pfs, r33
	alloc r33 = ar.pfs,0,2,0,0
	.body
	br.ret.sptk.many rp
	.endp c#
