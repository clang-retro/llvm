; RUN: llc -mtriple=m68k-linux-gnu -relocation-model=pic < %s | FileCheck %s --check-prefix=PIC
; RUN: llc -mtriple=m68k-linux-gnu -relocation-model=static < %s | FileCheck %s --check-prefix=STATIC
; RUN: llc -mtriple=m68k-unknown-amigaos < %s | FileCheck %s --check-prefix=RETRO
; RUN: llc -mtriple=m68k-atari-tos < %s | FileCheck %s --check-prefix=RETRO

; Under PIC the personality, LSDA and type-info pointers must be PC-relative
; (the personality and type info through an indirect DW.ref), or a position-
; independent executable is left with absolute relocations in .eh_frame and
; .gcc_except_table, which are read-only. Without PIC they stay absolute.
; AmigaOS and Atari TOS relocate only 32-bit words at even offsets, and the
; pointers in .eh_frame can be at odd offsets, so there the personality and
; LSDA pointers are PC-relative without PIC (and without DW.ref). The type
; table is aligned, so its entries stay absolute.

; PIC-LABEL: foo:
; PIC:         .cfi_personality 155, DW.ref.__gxx_personality_v0
; PIC-NEXT:    .cfi_lsda 27, .Lexception0
; PIC:         .byte 155 ; @TType Encoding = indirect pcrel sdata4
; PIC:         DW.ref.__gxx_personality_v0:

; STATIC-LABEL: foo:
; STATIC:         .cfi_personality 0, __gxx_personality_v0
; STATIC-NEXT:    .cfi_lsda 0, .Lexception0
; STATIC:         .byte 0 ; @TType Encoding = absptr

; RETRO-LABEL: foo:
; RETRO:         .cfi_personality 27, __gxx_personality_v0
; RETRO-NEXT:    .cfi_lsda 27, .Lexception0
; RETRO:         .byte 0 ; @TType Encoding = absptr
; RETRO-NOT:     DW.ref

@_ZTIi = external constant ptr

define i32 @foo() uwtable personality ptr @__gxx_personality_v0 {
entry:
  invoke void @bar()
          to label %try.cont unwind label %lpad

lpad:
  %0 = landingpad { ptr, i32 }
          catch ptr @_ZTIi
  ret i32 1

try.cont:
  ret i32 0
}

declare void @bar()

declare i32 @__gxx_personality_v0(...)
