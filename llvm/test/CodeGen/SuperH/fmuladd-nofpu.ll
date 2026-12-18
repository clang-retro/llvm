; RUN: llc -mtriple=sheb-unknown-elf -mcpu=sh2 < %s | FileCheck %s --check-prefix=SOFT
; RUN: llc -mtriple=sheb-unknown-elf -mcpu=sh-dsp < %s | FileCheck %s --check-prefix=SOFT
; RUN: llc -mtriple=sh4-unknown-elf -mcpu=sh4al-dsp < %s | FileCheck %s --check-prefix=SOFT
; RUN: llc -mtriple=sh4-unknown-elf -mcpu=sh4 < %s | FileCheck %s --check-prefix=FPU

; With no FPU, llvm.fmuladd is a soft-float multiply and add. A call to
; fmaf would need the math library and is slower. With an FPU, it is fmac.

; SOFT-LABEL: _f:
; SOFT-NOT: _fmaf
; SOFT: .long ___mulsf3
; SOFT: .long ___addsf3
; FPU-LABEL: _f:
; FPU: fmac fr0,
define float @f(float %a, float %b, float %c) {
  %r = call float @llvm.fmuladd.f32(float %a, float %b, float %c)
  ret float %r
}

declare float @llvm.fmuladd.f32(float, float, float)
