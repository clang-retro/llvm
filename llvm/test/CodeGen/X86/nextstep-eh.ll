; NeXTSTEP's linker (ld_classic) does not know the coalesced __eh_frame
; section, and a static program has no non-lazy pointers. The unwind
; tables go in a regular __TEXT,__eh_frame section, and the personality,
; LSDA, type information and FDE pointers are absolute (absptr).

; RUN: llc -mtriple=i386-next-nextstep3 < %s | FileCheck %s
; RUN: llc -mtriple=i386-next-nextstep3 -filetype=obj < %s -o %t.o
; RUN: llvm-readobj --sections %t.o | FileCheck %s --check-prefix=OBJ

@_ZTIi = external constant ptr

declare void @f()
declare i32 @__gxx_personality_v0(...)
declare ptr @__cxa_begin_catch(ptr)
declare void @__cxa_end_catch()

define i32 @g() personality ptr @__gxx_personality_v0 {
entry:
  invoke void @f() to label %ok unwind label %lpad
ok:
  ret i32 0
lpad:
  %lp = landingpad { ptr, i32 } catch ptr @_ZTIi
  %ex = extractvalue { ptr, i32 } %lp, 0
  %p = call ptr @__cxa_begin_catch(ptr %ex)
  call void @__cxa_end_catch()
  ret i32 1
}

; CHECK:       .cfi_personality 0, ___gxx_personality_v0
; CHECK:       .cfi_lsda 0, [[LSDA:L.*exception0]]
; CHECK:       [[LSDA]]:
; CHECK:       .byte 0 {{.*}} @TType Encoding = absptr
; CHECK:       .long __ZTIi
; CHECK-NOT:   non_lazy_ptr

; OBJ:         Name: __eh_frame
; OBJ-NEXT:    Segment: __TEXT
; OBJ:         Type: Regular
; OBJ-NOT:     __pointers
