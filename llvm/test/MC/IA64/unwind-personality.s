# The unwind directives of the IA-64 exception tables. The output is the same
# as the output of GNU as.
# RUN: llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj %s -o %t.o
# RUN: llvm-readelf -x .IA_64.unwind_info %t.o | FileCheck %s
# RUN: llvm-readobj -r %t.o | FileCheck %s --check-prefix=RELOC

# Header: version 1, flags 3 (EHANDLER and UHANDLER), 3 words of descriptors.
# R1 prologue rlen 7; pfs and rp in r34 and r35 (P7, P3); mem_stack_v at
# t=2 and psp in r36 (.vframe); X1 spill_psprel r4 at t=4, psp-16; X1
# spill_sprel r5 at t=6, sp+8. R1 body rlen 8 with B2 epilogue t=5. Then the
# personality routine (8 bytes, a relocation) and the data after
# .handlerdata.
# CHECK:      0x00000000 03000000 03000100 07e600b1 22e401b0
# CHECK-NEXT: 0x00000010 a3e102b0 24f90404 08f98506 0228c005
# CHECK-NEXT: 0x00000020 00000000 00000000 44332211

# RELOC:      .rela.IA_64.unwind_info {
# RELOC-NEXT:   0x20 R_IA64_LTOFF_FPTR64LSB __gxx_personality_v0 0x0
# RELOC-NEXT: }

        .text
        .global f#
        .proc f#
f#:
        .prologue
        .save ar.pfs, r34
        alloc r34 = ar.pfs, 1, 3, 1, 0
        .save rp, r35
        mov r35 = rp
        .vframe r36
        mov r36 = r12
        adds r12 = -32, r12
        ;;
        .spillpsp r4, 16
        st8 [r12] = r4
        .spillsp r5, 8
        st8 [r12] = r5
        .body
        br.call.sptk.many rp = g#
        ;;
        .restore sp
        mov r12 = r36
        mov rp = r35
        mov ar.pfs = r34
        br.ret.sptk.many rp
        .personality __gxx_personality_v0#
        .handlerdata
        data4 0x11223344
        .endp f#
