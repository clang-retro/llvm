# The .auto mode (the default) puts a stop before each instruction that
# violates a dependency. The bytes are the same as the bytes of the same
# code with the stops written in it.
# RUN: split-file %s %t
# RUN: llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj %t/auto.s \
# RUN:   -o %t/auto.o 2>&1 | count 0
# RUN: llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj %t/stops.s \
# RUN:   -o %t/stops.o
# RUN: llvm-objcopy -O binary -j .text %t/auto.o %t/auto.bin
# RUN: llvm-objcopy -O binary -j .text %t/stops.o %t/stops.bin
# RUN: cmp %t/auto.bin %t/stops.bin

#--- auto.s
        .text
f:
# RAW and WAW on general registers, also by a post-increment.
        add r2 = r3, r4
        add r5 = r2, r6
        ;;
        add r2 = r3, r4
        add r2 = r5, r6
        ;;
        ld8 r2 = [r3], 8
        add r4 = r3, r0
        ;;
# p0 never conflicts.
        cmp.eq p0, p6 = r2, r3
        cmp.eq p0, p7 = r4, r5
        ;;
# Complementary predicates.
        cmp.eq p6, p7 = r2, r3
        ;;
(p6)    mov r8 = 1
(p7)    mov r8 = 2
        ;;
# A label forgets the relations.
        cmp.eq p6, p7 = r2, r3
        ;;
.L1:
(p6)    mov r8 = 1
(p7)    mov r8 = 2
        ;;
# .pred.rel gives them again.
.L2:
        .pred.rel "mutex", p6, p7
(p6)    mov r8 = 1
(p7)    mov r8 = 2
        ;;
# An unc compare writes its targets also when its predicate is 0.
        cmp.eq p6, p7 = r2, r3
        ;;
(p6)    cmp.eq.unc p9, p8 = r32, r3
(p7)    cmp.eq.unc p9, p10 = r2, r3
        ;;
# A compare and a branch on its result; not an FP compare.
        cmp.eq p6, p7 = r2, r3
(p6)    br.cond.sptk .L1
        ;;
        fcmp.eq p6, p7 = f2, f3
(p6)    br.cond.sptk .L1
        ;;
# Parallel compares of the same type.
        cmp.eq.and p6, p7 = r2, r3
        cmp.ne.andcm p6, p7 = r4, r5
        ;;
        cmp.eq.or p6, p7 = r2, r3
        cmp.ne.and p6, p7 = r4, r5
        ;;
# A move to a branch register and a branch through it.
        mov b6 = r2
        br.call.sptk b0 = b6
        ;;
        mov b6 = r2
        mov r3 = b6
        ;;
# Implicit application registers.
        mov ar.ccv = r2
        cmpxchg8.acq r3 = [r4], r5, ar.ccv
        ;;
        st8.spill [r2] = r3
        ld8.fill r4 = [r5]
        ;;
        mov ar.lc = r2
        br.cloop.sptk .L1
        ;;
        mov ar.fpsr = r2
        fadd f2 = f3, f4
        ;;
        fadd f2 = f3, f4
        fadd f5 = f6, f7
        ;;
# The predicate mask of mov pr.
        mov pr = r2, 0x2
(p3)    add r8 = r9, r10
        ;;
        mov pr = r2, 0x8
(p3)    add r8 = r9, r10
        ;;
# A taken branch ends the path; a branch that is not taken clears its
# predicate.
        mov r2 = 1
        br.cond.sptk .L1
        mov r2 = 2
        ;;
(p6)    mov r2 = 1
(p6)    br.cond.sptk .L1
        mov r2 = 2
        ;;
# Indirect register files and the RSE.
        mov rr[r3] = r2
        mov r4 = rr[r5]
        ;;
        mov ar.bspstore = r2
        mov r3 = ar.bsp
        ;;
#--- stops.s
        .text
f:
# RAW and WAW on general registers, also by a post-increment.
        add r2 = r3, r4
        ;;
        add r5 = r2, r6
        ;;
        add r2 = r3, r4
        ;;
        add r2 = r5, r6
        ;;
        ld8 r2 = [r3], 8
        ;;
        add r4 = r3, r0
        ;;
# p0 never conflicts.
        cmp.eq p0, p6 = r2, r3
        cmp.eq p0, p7 = r4, r5
        ;;
# Complementary predicates.
        cmp.eq p6, p7 = r2, r3
        ;;
(p6)    mov r8 = 1
(p7)    mov r8 = 2
        ;;
# A label forgets the relations.
        cmp.eq p6, p7 = r2, r3
        ;;
.L1:
(p6)    mov r8 = 1
        ;;
(p7)    mov r8 = 2
        ;;
# .pred.rel gives them again.
.L2:
        .pred.rel "mutex", p6, p7
(p6)    mov r8 = 1
(p7)    mov r8 = 2
        ;;
# An unc compare writes its targets also when its predicate is 0.
        cmp.eq p6, p7 = r2, r3
        ;;
(p6)    cmp.eq.unc p9, p8 = r32, r3
        ;;
(p7)    cmp.eq.unc p9, p10 = r2, r3
        ;;
# A compare and a branch on its result; not an FP compare.
        cmp.eq p6, p7 = r2, r3
(p6)    br.cond.sptk .L1
        ;;
        fcmp.eq p6, p7 = f2, f3
        ;;
(p6)    br.cond.sptk .L1
        ;;
# Parallel compares of the same type.
        cmp.eq.and p6, p7 = r2, r3
        cmp.ne.andcm p6, p7 = r4, r5
        ;;
        cmp.eq.or p6, p7 = r2, r3
        ;;
        cmp.ne.and p6, p7 = r4, r5
        ;;
# A move to a branch register and a branch through it.
        mov b6 = r2
        br.call.sptk b0 = b6
        ;;
        mov b6 = r2
        ;;
        mov r3 = b6
        ;;
# Implicit application registers.
        mov ar.ccv = r2
        ;;
        cmpxchg8.acq r3 = [r4], r5, ar.ccv
        ;;
        st8.spill [r2] = r3
        ;;
        ld8.fill r4 = [r5]
        ;;
        mov ar.lc = r2
        ;;
        br.cloop.sptk .L1
        ;;
        mov ar.fpsr = r2
        ;;
        fadd f2 = f3, f4
        ;;
        fadd f2 = f3, f4
        fadd f5 = f6, f7
        ;;
# The predicate mask of mov pr.
        mov pr = r2, 0x2
(p3)    add r8 = r9, r10
        ;;
        mov pr = r2, 0x8
        ;;
(p3)    add r8 = r9, r10
        ;;
# A taken branch ends the path; a branch that is not taken clears its
# predicate.
        mov r2 = 1
        br.cond.sptk .L1
        mov r2 = 2
        ;;
(p6)    mov r2 = 1
(p6)    br.cond.sptk .L1
        mov r2 = 2
        ;;
# Indirect register files and the RSE.
        mov rr[r3] = r2
        ;;
        mov r4 = rr[r5]
        ;;
        mov ar.bspstore = r2
        ;;
        mov r3 = ar.bsp
        ;;
