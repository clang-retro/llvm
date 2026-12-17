# The dependency checks of the .explicit mode. The warnings are at the same
# lines as the warnings of GNU as 2.45 with -xexplicit.
# RUN: llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj %s -o /dev/null \
# RUN:   2>&1 | FileCheck %s --implicit-check-not=warning: \
# RUN:   --implicit-check-not=error:

        .text
        .explicit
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

# CHECK: depcheck.s:12:{{[0-9]+}}: warning: 'add' violates a RAW dependency on r2
# CHECK: depcheck.s:11:{{[0-9]+}}: note: the conflicting 'add' is here
# CHECK: depcheck.s:15:{{[0-9]+}}: warning: 'add' violates a WAW dependency on r2
# CHECK: depcheck.s:14:{{[0-9]+}}: note: the conflicting 'add' is here
# CHECK: depcheck.s:18:{{[0-9]+}}: warning: 'add' violates a RAW dependency on r3
# CHECK: depcheck.s:17:{{[0-9]+}}: note: the conflicting 'ld8' is here
# CHECK: depcheck.s:35:{{[0-9]+}}: warning: 'mov' may violate a WAW dependency on r8
# CHECK: depcheck.s:34:{{[0-9]+}}: note: the conflicting 'mov' is here
# CHECK: depcheck.s:47:{{[0-9]+}}: warning: 'cmp.eq.unc' may violate a WAW dependency on p9
# CHECK: depcheck.s:46:{{[0-9]+}}: note: the conflicting 'cmp.eq.unc' is here
# CHECK: depcheck.s:54:{{[0-9]+}}: warning: 'br.cond.sptk' may violate a RAW dependency on p6
# CHECK: depcheck.s:53:{{[0-9]+}}: note: the conflicting 'fcmp.eq' is here
# CHECK: depcheck.s:61:{{[0-9]+}}: warning: 'cmp.ne.and' violates a WAW dependency on p6
# CHECK: depcheck.s:60:{{[0-9]+}}: note: the conflicting 'cmp.eq.or' is here
# CHECK: depcheck.s:68:{{[0-9]+}}: warning: 'mov' violates a RAW dependency on b6
# CHECK: depcheck.s:67:{{[0-9]+}}: note: the conflicting 'mov' is here
# CHECK: depcheck.s:72:{{[0-9]+}}: warning: 'cmpxchg8.acq' violates a RAW dependency on ar.ccv
# CHECK: depcheck.s:71:{{[0-9]+}}: note: the conflicting 'mov' is here
# CHECK: depcheck.s:75:{{[0-9]+}}: warning: 'ld8.fill' violates a RAW dependency on ar.unat
# CHECK: depcheck.s:74:{{[0-9]+}}: note: the conflicting 'st8.spill' is here
# CHECK: depcheck.s:78:{{[0-9]+}}: warning: 'br.cloop.sptk' violates a RAW dependency on ar.lc
# CHECK: depcheck.s:77:{{[0-9]+}}: note: the conflicting 'mov' is here
# CHECK: depcheck.s:81:{{[0-9]+}}: warning: 'fadd' violates a RAW dependency on ar.fpsr
# CHECK: depcheck.s:80:{{[0-9]+}}: note: the conflicting 'mov' is here
# CHECK: depcheck.s:91:{{[0-9]+}}: warning: 'add' may violate a RAW dependency on p3
# CHECK: depcheck.s:90:{{[0-9]+}}: note: the conflicting 'mov' is here
# CHECK: depcheck.s:105:{{[0-9]+}}: warning: 'mov' violates a RAW dependency on rr[]
# CHECK: depcheck.s:104:{{[0-9]+}}: note: the conflicting 'mov' is here
# CHECK: depcheck.s:108:{{[0-9]+}}: warning: 'mov' violates a RAW dependency on the register stack
# CHECK: depcheck.s:107:{{[0-9]+}}: note: the conflicting 'mov' is here
