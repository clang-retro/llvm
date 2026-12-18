; RUN: llc -mtriple=alpha-pc-windows-gnu < %s | FileCheck %s
; RUN: llc -mtriple=alpha-pc-windows-gnu -filetype=obj < %s -o %t.obj
; RUN: llvm-readobj -r %t.obj | FileCheck %s --check-prefix=RELOC

; Each function gets a five-word entry in .pdata: the start, the end, the
; exception handler (0), the handler data (0) and the end of the prologue.
; The prologue ends after the stores of the callee-saved registers, so the
; Windows NT unwinder finds the saved registers.

declare void @use(ptr)

; CHECK-LABEL: saves:
; CHECK:         lda sp, -16(sp)
; CHECK-NEXT:    stq ra, 8(sp)
; CHECK-NEXT:  .Lprolog_end0:
; CHECK:         ret
; CHECK-NEXT:  .Lfunc_table_end0:
; CHECK:         .section .pdata,"dr"
; CHECK-NEXT:    .p2align 2, 0x0
; CHECK-NEXT:    .long saves
; CHECK-NEXT:    .long .Lfunc_table_end0
; CHECK-NEXT:    .long 0
; CHECK-NEXT:    .long 0
; CHECK-NEXT:    .long .Lprolog_end0
define void @saves() {
  %a = alloca i32
  call void @use(ptr %a)
  ret void
}

; A frame larger than 32 KiB is allocated in two steps, so the saves of the
; callee-saved registers have 16-bit displacements from sp.
; CHECK-LABEL: big:
; CHECK:         lda sp, -16(sp)
; CHECK-NEXT:    stq ra, 8(sp)
; CHECK-NEXT:    ldah sp, -1(sp)
; CHECK-NEXT:    lda sp, 25536(sp)
; CHECK-NEXT:  .Lprolog_end1:
; CHECK:         ldah sp, 1(sp)
; CHECK-NEXT:    lda sp, -25536(sp)
; CHECK-NEXT:    ldq ra, 8(sp)
; CHECK-NEXT:    lda sp, 16(sp)
; CHECK-NEXT:    ret
define void @big() {
  %a = alloca [40000 x i8]
  call void @use(ptr %a)
  ret void
}

; RELOC:      Section ({{[0-9]+}}) .pdata {
; RELOC-NEXT:   0x0 IMAGE_REL_ALPHA_REFLONG saves
; RELOC-NEXT:   0x4 IMAGE_REL_ALPHA_REFLONG .text
; RELOC-NEXT:   0x10 IMAGE_REL_ALPHA_REFLONG .text
; RELOC-NEXT:   0x14 IMAGE_REL_ALPHA_REFLONG big
; RELOC-NEXT:   0x18 IMAGE_REL_ALPHA_REFLONG .text
; RELOC-NEXT:   0x24 IMAGE_REL_ALPHA_REFLONG .text
; RELOC-NEXT: }
