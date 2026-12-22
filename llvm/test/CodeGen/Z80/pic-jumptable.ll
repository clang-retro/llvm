; The Z80 targets have no position-independent code: -relocation-model=pic
; gives static code. A jump table must have 16-bit absolute entries.
; RUN: llc -mtriple=z80 -relocation-model=pic < %s | FileCheck %s
; RUN: llc -mtriple=sm83 -relocation-model=pic < %s | FileCheck %s
; RUN: llc -mtriple=i8080 -relocation-model=pic < %s | FileCheck %s

; CHECK-LABEL: sel:
; CHECK: .short .LBB0_
define i16 @sel(i16 %x) {
entry:
  switch i16 %x, label %d [
    i16 0, label %a0
    i16 1, label %a1
    i16 2, label %a2
    i16 3, label %a3
    i16 4, label %a4
    i16 5, label %a5
    i16 6, label %a6
    i16 7, label %a7
    i16 8, label %a8
  ]
a0: ret i16 10
a1: ret i16 21
a2: ret i16 32
a3: ret i16 43
a4: ret i16 54
a5: ret i16 65
a6: ret i16 76
a7: ret i16 87
a8: ret i16 98
d:  ret i16 0
}
