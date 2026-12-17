# A label starts a new bundle but does not end the instruction group, as in
# GNU as: a ';;' after a label sets the stop at the end of the bundle before
# the label, and a dependency across a label is a violation. A loop branch
# (br.cloop) goes only in slot 2. The bytes and the warning are the same as
# GNU as 2.45 -xexplicit gives.
# RUN: llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj %s -o %t.o 2>&1 \
# RUN:   | FileCheck %s --check-prefix=WARN
# RUN: llvm-readobj -x .text %t.o | FileCheck %s

# WARN: labels.s:[[#@LINE+23]]:9: warning: 'add' violates a RAW dependency on r18
# WARN-NOT: warning

# MIB: add, nop.i, br.cloop in slot 2, with a stop at its end.
# CHECK:      0x00000000 11402414 00200000 000200a0 00000040
# MII with a stop: the ';;' after label g ends this bundle.
# CHECK-NEXT: 0x00000010 01703c20 00200000 00020000 00000400
# MII without a stop: the group goes on after label h.
# CHECK-NEXT: 0x00000020 00883820 00202099 50004000 00000400
# CHECK-NEXT: 0x00000030 01a8482c 00200000 00020000 00000400

        .text
        .explicit
f:
        add r8 = r9, r10
        br.cloop.sptk.few f
        ;;
        add r14 = r15, r16
g:
        ;;
        add r17 = r14, r16
        add r18 = r19, r20
h:
        add r21 = r18, r22
        ;;
