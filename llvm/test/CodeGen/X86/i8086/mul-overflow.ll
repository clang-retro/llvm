; A 16-bit signed multiply with overflow uses the one-operand IMUL of the
; 8086, which sets OF when the product does not fit in AX. The two-operand
; IMUL is a 386 instruction. IMUL sets CF as it sets OF, and the 8086 has no
; SETcc, so a JB gives the overflow bit. Both instruction selectors are checked.
; RUN: llc -mtriple=i8086-unknown-unknown -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=i8086-unknown-unknown -O0 -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=i8086-unknown-unknown -O0 -fast-isel=false -verify-machineinstrs < %s | FileCheck %s

define i16 @smulo(i16 %a, i16 %b, ptr %p) {
; CHECK-LABEL: smulo:
; CHECK-NOT:     imulw %{{[a-z]+}}, %{{[a-z]+}}
; CHECK:         imulw
; CHECK-NOT:     imulw %{{[a-z]+}}, %{{[a-z]+}}
; CHECK:         jb
; CHECK:         retw
  %r = call { i16, i1 } @llvm.smul.with.overflow.i16(i16 %a, i16 %b)
  %v = extractvalue { i16, i1 } %r, 0
  %o = extractvalue { i16, i1 } %r, 1
  store i16 %v, ptr %p
  %z = zext i1 %o to i16
  ret i16 %z
}
