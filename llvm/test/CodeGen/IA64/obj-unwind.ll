; RUN: llc -mtriple=ia64 -enable-tail-merge=false -filetype=obj < %s -o %t.o
; RUN: llvm-readelf -x .IA_64.unwind_info %t.o | FileCheck %s
; RUN: llvm-readobj -r %t.o | FileCheck %s --check-prefix=RELOC

; The object path writes the unwind sections itself. The times count slots
; from the start of each region: alloc is at t=0, the rp save at t=1 and the
; sp adjustment at t=2. An epilogue time counts back from the end of the
; body region to the 'adds r12' that restores sp.

; leaf: R1 prologue rlen 1, pfs_when 0, pfs_gr r34, R1 body rlen 5.
; CHECK:      0x00000000 01000000 00000100 01e600b1 22250000
; multi_epilogue: R1 prologue rlen 3 with pfs, rp and mem_stack_f 32; an R1
; body region of 18 slots with label_state 1 and the first epilogue; then the
; block after that return opens an R1 body region of 12 slots with
; copy_state 1 and the second epilogue.
; CHECK-NEXT: 0x00000010 03000000 00000100 03e600b1 21e401b0
; CHECK-NEXT: 0x00000020 a2e00202 3281c002 2ca1c002 00000000

; RELOC:      .rela.IA_64.unwind {
; RELOC-NEXT:   0x0 R_IA64_SEGREL64LSB .text 0x0
; RELOC-NEXT:   0x8 R_IA64_SEGREL64LSB .text 0x20
; RELOC-NEXT:   0x10 R_IA64_SEGREL64LSB .IA_64.unwind_info 0x0
; RELOC-NEXT:   0x18 R_IA64_SEGREL64LSB .text 0x20
; RELOC-NEXT:   0x20 R_IA64_SEGREL64LSB .text 0xD0
; RELOC-NEXT:   0x28 R_IA64_SEGREL64LSB .IA_64.unwind_info 0x10
; RELOC-NEXT: }

declare void @ext1(i32)

define i32 @leaf(i32 %a, i32 %b) {
  %s = add i32 %a, %b
  ret i32 %s
}

define void @multi_epilogue(i32 %x) {
entry:
  %c = icmp eq i32 %x, 0
  br i1 %c, label %a, label %b
a:
  call void @ext1(i32 11)
  ret void
b:
  call void @ext1(i32 22)
  ret void
}
