; RUN: llc -verify-machineinstrs -mtriple=sh4-unknown-elf -O0 < %s | FileCheck %s
; RUN: llc -verify-machineinstrs -mtriple=sh4-unknown-elf < %s | FileCheck %s

; A byval argument is copied into the argument area in the call sequence.
; The copy must not be a call to memcpy (a call in a call sequence).

%struct.va = type { ptr, ptr, ptr, ptr, ptr }

declare void @take(ptr, ptr byval(%struct.va) align 4)

; CHECK-LABEL: pass:
; CHECK-NOT:   memcpy
; CHECK:       jsr
define void @pass(ptr %f, ptr byval(%struct.va) align 4 %ap) optsize {
  call void @take(ptr %f, ptr byval(%struct.va) align 4 %ap)
  ret void
}
