; RUN: llc -O2 -zp-avail=200 < %s | FileCheck %s --check-prefix=MOS
; RUN: llc -O2 -zp-avail=200 -mcpu=moshuc6280 < %s | FileCheck %s --check-prefix=HUC

; The address of a stack object in the zero page has the page of the zero page
; as its high byte: $00 on the 6502 and $20 on the HuC6280.

target datalayout = "e-m:e-p:16:8-p1:8:8-i16:8-i32:8-i64:8-f32:8-f64:8-a:8-Fi8-n8"
target triple = "mos"

declare void @use(ptr)

define void @local_addr() norecurse {
; MOS-LABEL: local_addr:
; MOS:         ldx #mos8(.Llocal_addr_zp_stk)
; MOS-NEXT:    ldy #mos8(0)
;
; HUC-LABEL: local_addr:
; HUC:         ldx #mos8(.Llocal_addr_zp_stk)
; HUC-NEXT:    ldy #mos8(32)
entry:
  %buf = alloca [4 x i8], align 1
  call void @use(ptr %buf)
  ret void
}
