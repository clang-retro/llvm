# On OS-9 the unwind tables go in the data area, which the kernel relocates,
# so the start address of an FDE is absolute (DW_EH_PE_absptr), not
# PC-relative. Other m68k targets keep pcrel|sdata4.
# RUN: llvm-mc -triple m68k-unknown-cdi -filetype=obj %s -o - \
# RUN:   | llvm-readobj -r - | FileCheck %s --check-prefix=OS9
# RUN: llvm-mc -triple m68k-unknown-linux -filetype=obj %s -o - \
# RUN:   | llvm-readobj -r - | FileCheck %s --check-prefix=LINUX

# OS9: Section ({{[0-9]+}}) .rela.eh_frame {
# OS9-NEXT: R_68K_32 .text 0x0
# LINUX: Section ({{[0-9]+}}) .rela.eh_frame {
# LINUX-NEXT: R_68K_PC32 .text 0x0

	.text
	.globl	f
f:
	.cfi_startproc
	rts
	.cfi_endproc
