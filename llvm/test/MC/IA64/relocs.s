# The relocation specifiers select the same relocations as in GNU as 2.45.
# The offset of a relocation in code is bundle + slot.
# RUN: llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj %s -o %t.o
# RUN: llvm-readobj -r %t.o | FileCheck %s

        .text
f:
        addl    r14 = @ltoff(g#), gp
        addl    r15 = @ltoff(@fptr(h#)), gp
        ;;
        addl    r16 = @gprel(g#), gp
        adds    r17 = @tprel(t#), r13
        addl    r18 = @ltoff(@tprel(t#)), gp
        addl    r19 = @ltoff(@dtpmod(t#)), gp
        addl    r20 = @ltoff(@dtprel(t#)), gp
        ;;
        movl    r21 = g#
        movl    r22 = @gprel(g#)
        br.call.sptk.many rp = h#
        brl.call.sptk.many rp = h#
        br.cond.sptk.few f
        ;;
        chk.s.m r2, h#
        chk.a.nc r3, h#
        ;;
        fchkf   h#
        ;;
        .data
        data8   @fptr(h#)
        data8   g# + 8
        data4.ua @secrel(g#)
        data8   @segrel(g#)
        data8   @dtprel(t#)

# CHECK: Section (3) .rela.text {
# CHECK-NEXT:     0x0 R_IA64_LTOFF22 g 0x0
# CHECK-NEXT:     0x1 R_IA64_LTOFF_FPTR22 h 0x0
# CHECK-NEXT:     0x2 R_IA64_GPREL22 g 0x0
# CHECK-NEXT:     0x10 R_IA64_TPREL14 t 0x0
# CHECK-NEXT:     0x11 R_IA64_LTOFF_TPREL22 t 0x0
# CHECK-NEXT:     0x12 R_IA64_LTOFF_DTPMOD22 t 0x0
# CHECK-NEXT:     0x20 R_IA64_LTOFF_DTPREL22 t 0x0
# CHECK-NEXT:     0x31 R_IA64_IMM64 g 0x0
# CHECK-NEXT:     0x41 R_IA64_GPREL64I g 0x0
# CHECK-NEXT:     0x52 R_IA64_PCREL21B h 0x0
# CHECK-NEXT:     0x61 R_IA64_PCREL60B h 0x0
# CHECK-NEXT:     0x80 R_IA64_PCREL21M h 0x0
# CHECK-NEXT:     0x81 R_IA64_PCREL21B h 0x0
# CHECK-NEXT:     0x91 R_IA64_PCREL21F h 0x0
# CHECK-NEXT: }
# CHECK: Section (5) .rela.data {
# CHECK-NEXT:     0x0 R_IA64_FPTR64LSB h 0x0
# CHECK-NEXT:     0x8 R_IA64_DIR64LSB g 0x8
# CHECK-NEXT:     0x10 R_IA64_SECREL32LSB g 0x0
# CHECK-NEXT:     0x18 R_IA64_SEGREL64LSB g 0x0
# CHECK-NEXT:     0x20 R_IA64_DTPREL64LSB t 0x0
# CHECK-NEXT: }
# CHECK-NEXT: ]
