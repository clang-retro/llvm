; NeXTSTEP on the 68k: Mach-O with C names that start with "_", absolute
; addresses (the large code model), weak definitions in coalesced sections
; (ld_classic takes them only there), and static constructors and
; destructors in __TEXT,__constructor and __TEXT,__destructor, which the
; SDK's start code runs (NeXTSTEP has no __cxa_atexit).

; RUN: llc -mtriple=m68k-next-nextstep3 < %s | FileCheck %s
; RUN: llc -mtriple=m68k-next-nextstep3 -filetype=obj < %s -o %t.o
; RUN: llvm-readobj -h --sections %t.o | FileCheck %s --check-prefix=OBJ

@g = global i32 1, align 2
@w = weak global i32 2, align 2
@llvm.global_ctors = appending global [1 x { i32, ptr, ptr }] [{ i32, ptr, ptr } { i32 65535, ptr @ctor, ptr null }]
@llvm.global_dtors = appending global [1 x { i32, ptr, ptr }] [{ i32, ptr, ptr } { i32 65535, ptr @dtor, ptr null }]

; CHECK-LABEL: _get:
; CHECK:         move.l #_w, %a0
; CHECK-NEXT:    move.l _g, %d0
; CHECK-NEXT:    add.l (%a0), %d0
; CHECK-NEXT:    rts
define i32 @get() nounwind {
  %a = load i32, ptr @g
  %b = load i32, ptr @w
  %c = add i32 %a, %b
  ret i32 %c
}

; CHECK-LABEL: _ctor:
define void @ctor() nounwind {
  ret void
}

; CHECK-LABEL: _dtor:
define void @dtor() nounwind {
  ret void
}

; CHECK:       .section __DATA,__datacoal_nt,coalesced
; CHECK-NEXT:  .globl _w
; CHECK-NEXT:  .weak_definition _w
; CHECK:       .section __TEXT,__constructor
; CHECK-NEXT:  .p2align 2
; CHECK-NEXT:  .long _ctor
; CHECK:       .section __TEXT,__destructor
; CHECK-NEXT:  .p2align 2
; CHECK-NEXT:  .long _dtor
; CHECK-NOT:   ___cxa_atexit

; OBJ:     CpuType: 0x6
; OBJ:     Name: __datacoal_nt
; OBJ:     Type: Coalesced (0xB)
; OBJ:     Name: __constructor
; OBJ:     Name: __destructor
