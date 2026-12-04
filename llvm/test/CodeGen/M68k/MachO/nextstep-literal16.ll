; NeXTSTEP's linker (ld_classic) does not know the 16-byte literal section
; type (S_16BYTE_LITERALS). A 16-byte constant goes in __TEXT,__const.

; RUN: llc -mtriple=m68k-next-nextstep3 < %s | FileCheck %s
; RUN: llc -mtriple=m68k-next-nextstep3 -filetype=obj < %s -o %t.o
; RUN: llvm-readobj --sections %t.o | FileCheck %s --check-prefix=OBJ

@c = private unnamed_addr constant [4 x i32] [i32 1, i32 2, i32 3, i32 4], align 2

; CHECK-NOT:   __literal16
; CHECK:       .section __TEXT,__const
; CHECK:       {{[lL]}}_c:
; CHECK-NEXT:    .long 1
; OBJ-NOT:     __literal16
define ptr @get() nounwind {
  ret ptr @c
}
