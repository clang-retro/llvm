; Check the bundles that the integrated assembler writes. The bytes were
; checked against GNU as 2.45, which picks the same slots (the templates of
; some bundles differ, but both are correct).
; RUN: llc -mtriple=ia64 -filetype=obj < %s -o %t.o
; RUN: llvm-readobj -x .text %t.o | FileCheck %s

define i64 @add(i64 %a, i64 %b) {
  %r = add i64 %a, %b
  ret i64 %r
}

define i64 @big() {
  ret i64 81985529216486895
}

define i64 @call(i64 %a) {
  %r = call i64 @add(i64 %a, i64 1)
  ret i64 %r
}

; CHECK: Hex dump of section '.text':
; CHECK-NEXT: 0x00000000 02100d06 80058000 85004000 2002aa00
; CHECK-NEXT: 0x00000010 11000000 01000000 00020080 08008400
; CHECK-NEXT: 0x00000020 05000502 80858967 45230100 f1766d66
; CHECK-NEXT: 0x00000030 11000000 01000000 01550080 08008400
; CHECK-NEXT: 0x00000040 00081506 80052002 00620080 0166fc8c
; CHECK-NEXT: 0x00000050 01180140 0021400a 00004200 04080084
; CHECK-NEXT: 0x00000060 11000000 01000000 00020000 00000050
; CHECK-NEXT: 0x00000070 00080040 00210008 01550000 200a0007
; CHECK-NEXT: 0x00000080 11608018 00210000 00020080 08008400
