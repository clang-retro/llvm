; RUN: llc -mtriple=m68k-next-nextstep3 -mcpu=M68030 -filetype=obj %s -o - \
; RUN:   | llvm-readobj -r - | FileCheck %s

; ld_classic can take a weak definition from another object file, or move
; it in a coalesced section. A branch from one weak definition to another
; in the same section must keep its relocation. NeXTSTEP on 68k does not use
; .subsections_via_symbols, so the assembler must not resolve the branch.

; The pc-relative (1) external (1) relocation of the branch in _Znaj.
; CHECK:      Section __textcoal_nt {
; CHECK-NEXT:   0x1C 1 2 1 0 __Znwj
; CHECK-NEXT:   0xE 0 2 1 0 _malloc

define weak ptr @_Znwj(i32 %n) optsize {
  %p = call ptr @malloc(i32 %n)
  ret ptr %p
}

define weak ptr @_Znaj(i32 %n) optsize {
  %r = tail call ptr @_Znwj(i32 %n)
  ret ptr %r
}

declare ptr @malloc(i32)
