# The unwind directives that this assembler does not write, and wrong uses
# of the others, are errors.
# RUN: not llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj %s -o /dev/null 2>&1 | FileCheck %s

# CHECK: [[@LINE+1]]:{{[0-9]+}}: error: '.personality' is not supported by the integrated assembler
        .personality __gxx_personality_v0#
# CHECK: [[@LINE+1]]:{{[0-9]+}}: error: '.spill' is not supported by the integrated assembler
        .spill 0
# CHECK: [[@LINE+1]]:{{[0-9]+}}: error: .save of 'b1' is not supported
        .save b1, r33
# CHECK: [[@LINE+1]]:{{[0-9]+}}: error: expected a general register
        .save rp, f2
# CHECK: [[@LINE+1]]:{{[0-9]+}}: error: .prologue with a mask and a register is not supported
        .prologue 12, r32
# CHECK: [[@LINE+1]]:{{[0-9]+}}: error: expected 'sp'
        .restore r12

# CHECK: error: an unwind directive must be between .proc and .endp
        .body

        .proc f#
f#:
        .prologue
        .fframe 24
        adds r12 = -24, r12
        .body
        .save rp, r34
        mov r34 = rp
        br.ret.sptk.many rp
# CHECK: error: the .fframe size must be a multiple of 16
        .endp f#

        .proc g#
g#:
        .prologue
        .restore sp
        nop.m 0
        .body
        br.ret.sptk.many rp
# CHECK: error: .restore must be in a body region
        .endp g#

# CHECK: error: .endp without .proc
        .endp
