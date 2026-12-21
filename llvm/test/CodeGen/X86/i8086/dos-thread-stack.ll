; On DOS in the models with far data, a thread of the C library (pthread.h)
; runs on a stack in a segment of its own, so SS is not DS. Locals reached
; through BX, SI or DI get an SS override there. In the models with near
; data, thread stacks are in DGROUP and SS is DS.
; RUN: llc -mtriple=i8086-pc-msdos -target-abi=large < %s | FileCheck %s --check-prefix=FAR
; RUN: llc -mtriple=i8086-pc-msdos -target-abi=compact < %s | FileCheck %s --check-prefix=FAR
; RUN: llc -mtriple=i8086-pc-msdos -target-abi=huge < %s | FileCheck %s --check-prefix=FAR
; RUN: llc -mtriple=i8086-pc-msdos -target-abi=small < %s | FileCheck %s --check-prefix=NEAR
; RUN: llc -mtriple=i8086-pc-msdos -target-abi=medium < %s | FileCheck %s --check-prefix=NEAR

declare void @use(ptr)

; An access through a register to a local, which is not BP-relative.
; FAR-LABEL:  _byreg:
; FAR:        movw %ss:(%si), %ax
; NEAR-LABEL: _byreg:
; NEAR:       movw (%si), %ax
define i16 @byreg(i1 %c) {
  %a = alloca i16, align 2
  %b = alloca i16, align 2
  call void @use(ptr %a)
  call void @use(ptr %b)
  %p = select i1 %c, ptr %a, ptr %b
  %v = load i16, ptr %p, align 2
  ret i16 %v
}

; No override on a frame index: BP already uses SS.
; FAR-LABEL:  _frame:
; FAR-NOT:    %ss:(
; FAR:        retw
define i16 @frame() {
  %a = alloca i16, align 2
  call void @use(ptr %a)
  %v = load i16, ptr %a, align 2
  ret i16 %v
}
