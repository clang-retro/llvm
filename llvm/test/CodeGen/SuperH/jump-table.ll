; RUN: llc -verify-machineinstrs -mtriple=sh4-unknown-elf < %s | FileCheck %s

; The jump table must stay: the jmp names it, so the branch folder keeps it.

; CHECK-LABEL: sw:
; CHECK:       jmp @r{{[0-9]+}}
; CHECK:       .LJTI0_0:
; CHECK-NEXT:    .long .LBB0_
define i32 @sw(i32 %x) {
entry:
  switch i32 %x, label %def [
    i32 0, label %a
    i32 1, label %b
    i32 2, label %c
    i32 3, label %d
    i32 4, label %e
    i32 5, label %f
  ]
a: ret i32 10
b: ret i32 21
c: ret i32 32
d: ret i32 43
e: ret i32 54
f: ret i32 65
def: ret i32 0
}
