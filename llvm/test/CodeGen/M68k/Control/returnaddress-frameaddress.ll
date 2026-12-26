; RUN: llc -mtriple=m68k-unknown-amigaos -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=m68k -verify-machineinstrs < %s | FileCheck %s --check-prefix=ELF

; llvm.returnaddress and llvm.frameaddress must not crash. Depth 0 reads the
; return address slot. A depth above 0 walks the frame pointer chain. AmigaOS
; uses A5 as the frame pointer, other targets use A6. The ELF target returns
; pointers in A0.

declare ptr @llvm.returnaddress(i32)
declare ptr @llvm.frameaddress.p0(i32)

define ptr @ra0() {
; CHECK-LABEL: ra0:
; CHECK:      move.l (0,%sp), %d0
; CHECK-NEXT: rts
  %r = call ptr @llvm.returnaddress(i32 0)
  ret ptr %r
}

define ptr @ra1() {
; CHECK-LABEL: ra1:
; CHECK:      link.w %a5, #0
; CHECK:      move.l (%a5), %a0
; CHECK-NEXT: move.l (4,%a0), %d0
; CHECK-NEXT: unlk %a5
; ELF-LABEL: ra1:
; ELF:      link.w %a6, #0
; ELF:      move.l (%a6), %a0
; ELF-NEXT: move.l (4,%a0), %a0
  %r = call ptr @llvm.returnaddress(i32 1)
  ret ptr %r
}

define ptr @fa0() {
; CHECK-LABEL: fa0:
; CHECK:      link.w %a5, #0
; CHECK:      move.l %a5, %d0
; CHECK-NEXT: unlk %a5
; ELF-LABEL: fa0:
; ELF:      move.l %a6, %a0
  %r = call ptr @llvm.frameaddress.p0(i32 0)
  ret ptr %r
}
