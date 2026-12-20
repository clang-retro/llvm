; RUN: llc -mtriple=m68k-linux -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=m68k-linux -O0 -verify-machineinstrs < %s | FileCheck %s

; A test of a single bit with a constant bit number uses the immediate form
; of btst. The bit number stays an immediate: it is not put in a register.

; CHECK-LABEL: f:
; CHECK:       btst #9, %d{{[0-7]}}
define i32 @f(ptr %p) {
entry:
  %bf.load = load i16, ptr %p, align 2
  %bf.lshr = lshr i16 %bf.load, 9
  %bf.clear = and i16 %bf.lshr, 1
  %tobool = icmp ne i16 %bf.clear, 0
  br i1 %tobool, label %a, label %b
a:
  ret i32 1
b:
  ret i32 0
}
