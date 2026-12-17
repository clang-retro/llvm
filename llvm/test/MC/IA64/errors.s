# The parser reports the line of each error.
# RUN: not llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj %s -o /dev/null 2>&1 | FileCheck %s

# CHECK: [[@LINE+1]]:{{[0-9]+}}: error: unknown instruction 'frob'
        frob    r1 = r2
# CHECK: [[@LINE+1]]:{{[0-9]+}}: error: invalid operands for 'adds'
        adds    r1 = 8192, r2
# CHECK: [[@LINE+1]]:{{[0-9]+}}: error: invalid operands for 'addl'
        addl    r1 = 5, r4
# CHECK: [[@LINE+1]]:{{[0-9]+}}: error: invalid operands for 'ld8'
        ld8     f1 = [r2]
# CHECK: [[@LINE+1]]:{{[0-9]+}}: error: expected a predicate register
(r6)    mov     r1 = r2
# CHECK: [[@LINE+1]]:{{[0-9]+}}: error: unknown relocation specifier '@foo'
        addl    r1 = @foo(x), gp
# CHECK: [[@LINE+1]]:{{[0-9]+}}: error: invalid frame size in alloc
        alloc   r1 = ar.pfs, 90, 10, 0, 0
# CHECK: [[@LINE+1]]:{{[0-9]+}}: error: '}' without '{'
}
