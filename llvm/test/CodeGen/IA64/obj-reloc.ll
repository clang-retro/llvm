; Check the relocations, the machine and the flags of an object that the
; integrated assembler writes. Each relocation is at bundle + slot.
; RUN: llc -mtriple=ia64-unknown-linux-gnu -filetype=obj < %s -o %t.o
; RUN: llvm-readobj -h -r %t.o | FileCheck %s

; CHECK:      Machine: EM_IA_64 (0x32)
; CHECK:      Flags [ (0x10)
; CHECK:      Section ({{[0-9]+}}) .rela.text {
; CHECK-NEXT:   0x10 R_IA64_LTOFF22 g 0x0
; CHECK-NEXT:   0x32 R_IA64_PCREL21B callee 0x0
; CHECK-NEXT:   0x41 R_IA64_TPREL64I tl 0x0
; CHECK-NEXT:   0x50 R_IA64_LTOFF_TPREL22 tv 0x0
; CHECK-NEXT:   0xC1 R_IA64_LTOFF_FPTR22 callee 0x0
; CHECK-NEXT: }
; CHECK:      Section ({{[0-9]+}}) .rela.data {
; CHECK-NEXT:   0x8 R_IA64_FPTR64LSB callee 0x0
; CHECK-NEXT: }

@g = global i32 5
@tv = thread_local global i32 0
@tl = thread_local(localexec) global i32 0
@fp = global ptr @callee

declare i32 @callee(i32)

define i32 @use() {
  %a = load i32, ptr @g
  %b = call i32 @callee(i32 %a)
  %c = load i32, ptr @tv
  %d = load i32, ptr @tl
  %e = add i32 %b, %c
  %f = add i32 %e, %d
  ret i32 %f
}

define ptr @addr() {
  ret ptr @callee
}
