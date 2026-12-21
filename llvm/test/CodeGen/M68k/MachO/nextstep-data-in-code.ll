; NeXTSTEP's linker (ld_classic) does not know the LC_DATA_IN_CODE load
; command. A jump table in the code has no data region directives.

; RUN: llc -mtriple=m68k-next-nextstep3 < %s | FileCheck %s
; RUN: llc -mtriple=m68k-next-nextstep3 -filetype=obj < %s -o %t.o
; RUN: llvm-objdump --macho --private-headers %t.o | FileCheck %s --check-prefix=OBJ

; CHECK-NOT:   .data_region
; OBJ-NOT:     LC_DATA_IN_CODE

define i32 @f(i32 %x) nounwind {
entry:
  switch i32 %x, label %d [
    i32 0, label %a
    i32 1, label %b
    i32 2, label %c
    i32 3, label %e
    i32 4, label %g
  ]
a:
  ret i32 10
b:
  ret i32 21
c:
  ret i32 32
e:
  ret i32 43
g:
  ret i32 54
d:
  ret i32 0
}
