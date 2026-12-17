# The eight forms of lfetch. The bytes are the bytes that GNU as 2.45 writes
# for the same file.
# RUN: llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj %s -o %t.o
# RUN: llvm-readobj -x .text %t.o | FileCheck %s

        .text
{ .mii
        lfetch [r9]
        nop.i 0
        nop.i 0 ;;
}
{ .mii
        lfetch.nt1 [r9]
        nop.i 0
        nop.i 0 ;;
}
{ .mii
        lfetch.nt2 [r9]
        nop.i 0
        nop.i 0 ;;
}
{ .mii
        lfetch.nta [r9]
        nop.i 0
        nop.i 0 ;;
}
{ .mii
        lfetch.excl [r9]
        nop.i 0
        nop.i 0 ;;
}
{ .mii
        lfetch.excl.nt1 [r9]
        nop.i 0
        nop.i 0 ;;
}
{ .mii
        lfetch.excl.nt2 [r9]
        nop.i 0
        nop.i 0 ;;
}
{ .mii
        lfetch.excl.nta [r9]
        nop.i 0
        nop.i 0 ;;
}

# CHECK:      0x00000000 01000012 60190000 00020000 00000400
# CHECK-NEXT: 0x00000010 01000012 62190000 00020000 00000400
# CHECK-NEXT: 0x00000020 01000012 64190000 00020000 00000400
# CHECK-NEXT: 0x00000030 01000012 66190000 00020000 00000400
# CHECK-NEXT: 0x00000040 01000012 68190000 00020000 00000400
# CHECK-NEXT: 0x00000050 01000012 6a190000 00020000 00000400
# CHECK-NEXT: 0x00000060 01000012 6c190000 00020000 00000400
# CHECK-NEXT: 0x00000070 01000012 6e190000 00020000 00000400
