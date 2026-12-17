; RUN: llc -mtriple=mipsel-pc-windows-gnu -O2 < %s | FileCheck %s
; RUN: llc -mtriple=mipsel-pc-windows-gnu -O2 -filetype=obj < %s \
; RUN:   | llvm-readobj --sections --relocations - | FileCheck %s --check-prefix=OBJ

;; Windows NT on MIPS: each function has a five-word .pdata entry
;; (BeginAddress, EndAddress, ExceptionHandler, HandlerData,
;; PrologEndAddress). The prologue instructions stay before PrologEndAddress,
;; also when the delay slot filler looks for an instruction for a call.

declare i32 @g(i32)

; CHECK-LABEL: leaf:
; CHECK:       .Lprolog_end0:
; CHECK:       jr $ra
; CHECK:       .Lfunc_table_end0:
; CHECK-NEXT:  .section .pdata,"dr"
; CHECK-NEXT:  .p2align 2
; CHECK-NEXT:  .long leaf
; CHECK-NEXT:  .long .Lfunc_table_end0
; CHECK-NEXT:  .long 0
; CHECK-NEXT:  .long 0
; CHECK-NEXT:  .long .Lprolog_end0
define i32 @leaf(i32 %x) {
  %r = mul i32 %x, 3
  ret i32 %r
}

; CHECK-LABEL: nonleaf:
; CHECK:       addiu $sp, $sp, -24
; CHECK-NEXT:  sw $ra, 20($sp)
; CHECK-NEXT:  sw $16, 16($sp)
; CHECK-NEXT:  .Lprolog_end1:
; CHECK-NEXT:  move $16, $4
; CHECK-NEXT:  jal g
; CHECK:       .Lfunc_table_end1:
; CHECK-NEXT:  .section .pdata,"dr"
; CHECK-NEXT:  .p2align 2
; CHECK-NEXT:  .long nonleaf
; CHECK-NEXT:  .long .Lfunc_table_end1
; CHECK-NEXT:  .long 0
; CHECK-NEXT:  .long 0
; CHECK-NEXT:  .long .Lprolog_end1
define i32 @nonleaf(i32 %a) {
  %r = call i32 @g(i32 0)
  %s = add i32 %r, %a
  ret i32 %s
}

;; A COMDAT function has its entry in a .pdata$<name> COMDAT section, as
;; on the other mingw targets.
; CHECK-LABEL: odr:
; CHECK:       .section .pdata$odr,"dr"
; CHECK-NEXT:  .linkonce discard
; CHECK-NEXT:  .p2align 2
; CHECK-NEXT:  .long odr
$odr = comdat any
define linkonce_odr i32 @odr(i32 %x) comdat {
  %r = call i32 @g(i32 %x)
  ret i32 %r
}

; OBJ:      Name: .pdata (
; OBJ-NEXT: VirtualSize:
; OBJ-NEXT: VirtualAddress:
; OBJ-NEXT: RawDataSize: 0x28
; OBJ:      Name: .pdata$odr
; OBJ-NEXT: VirtualSize:
; OBJ-NEXT: VirtualAddress:
; OBJ-NEXT: RawDataSize: 0x14
; OBJ:      Relocations [
; OBJ:        Section ({{[0-9]+}}) .pdata {
; OBJ-NEXT:     0x0 IMAGE_REL_MIPS_REFWORD leaf (
; OBJ-NEXT:     0x4 IMAGE_REL_MIPS_REFWORD .text (
; OBJ-NEXT:     0x10 IMAGE_REL_MIPS_REFWORD .text (
; OBJ-NEXT:     0x14 IMAGE_REL_MIPS_REFWORD nonleaf (
; OBJ-NEXT:     0x18 IMAGE_REL_MIPS_REFWORD .text (
; OBJ-NEXT:     0x24 IMAGE_REL_MIPS_REFWORD .text (
; OBJ-NEXT:   }
; OBJ:        Section ({{[0-9]+}}) .pdata$odr {
; OBJ-NEXT:     0x0 IMAGE_REL_MIPS_REFWORD odr
; OBJ-NEXT:     0x4 IMAGE_REL_MIPS_REFWORD .text$odr
; OBJ-NEXT:     0x10 IMAGE_REL_MIPS_REFWORD .text$odr
; OBJ-NEXT:   }
