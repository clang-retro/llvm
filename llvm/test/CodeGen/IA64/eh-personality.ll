; RUN: llc -mtriple=ia64-unknown-linux-gnu < %s | FileCheck %s
; RUN: llc -mtriple=ia64-unknown-linux-gnu -filetype=obj < %s -o %t.o
; RUN: llvm-readobj -r %t.o | FileCheck %s --check-prefix=RELOC

; The IA-64 exception tables: the unwind information of a procedure with
; landing pads names the personality routine (.personality), and its
; language-specific data area (the LSDA) follows .handlerdata, before .endp.
; The landing pad gets the exception object in r15 and the selector in r16.

declare void @may_throw(i64)
declare i32 @__gxx_personality_v0(...)
declare ptr @__cxa_begin_catch(ptr)
declare void @__cxa_end_catch()

@_ZTIi = external constant ptr

; CHECK:       .proc catch_int#
; CHECK-LABEL: catch_int#:
; CHECK:       br.call.sptk rp = may_throw#
; A call that can throw before the first try range has a call-site entry
; with no landing pad, so the personality routine does not terminate.
; CHECK:       br.call.sptk rp = may_throw#
; CHECK:       mov out0 = r15
; CHECK:       br.call.sptk rp = __cxa_begin_catch#
; CHECK:       .personality __gxx_personality_v0#
; CHECK-NEXT:  .handlerdata
; CHECK:       GCC_except_table0#:
; CHECK:       >> Call Site 1 <<
; CHECK:       has no landing pad
; CHECK:       >> Call Site 2 <<
; CHECK:       jumps to
; CHECK:       data8.ua _ZTIi#
; CHECK:       .endp catch_int#
define i64 @catch_int(i64 %x) personality ptr @__gxx_personality_v0 {
entry:
  call void @may_throw(i64 1)
  invoke void @may_throw(i64 %x)
          to label %done unwind label %lpad
done:
  ret i64 0
lpad:
  %lp = landingpad { ptr, i32 }
          catch ptr @_ZTIi
  %exn = extractvalue { ptr, i32 } %lp, 0
  %obj = call ptr @__cxa_begin_catch(ptr %exn)
  call void @__cxa_end_catch()
  ret i64 1
}

; A function without landing pads ends its procedure after its code.
; CHECK-LABEL: no_eh#:
; CHECK:       br.ret.sptk.many rp
; CHECK-NEXT:  .endp no_eh#
; CHECK-NEXT:  .Lfunc_end1:
define void @no_eh() nounwind {
  ret void
}

; The unwind information holds the linkage table offset of the function
; descriptor of the personality routine, and the LSDA the type information.
; RELOC: .rela.IA_64.unwind_info {
; RELOC:   R_IA64_LTOFF_FPTR64LSB __gxx_personality_v0 0x0
; RELOC:   R_IA64_DIR64LSB _ZTIi 0x0
; RELOC: }
