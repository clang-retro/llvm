; Windows NT on PowerPC: the code generation that C++ programs need.
; Thread-local variables use emulated TLS, calls through a pointer do not
; use r11, a by-value aggregate of 8 or more bytes starts at an 8-byte
; aligned offset and takes only whole words, and C++ exceptions use DWARF
; CFI and an .eh_frame section in the object.

; RUN: llc -mtriple=powerpcle-w64-windows-gnu -exception-model=dwarf -O2 \
; RUN:   -verify-machineinstrs < %s | FileCheck %s
; RUN: llc -mtriple=powerpcle-w64-windows-gnu -exception-model=dwarf -O0 \
; RUN:   -verify-machineinstrs < %s | FileCheck %s --check-prefix=O0
; RUN: llc -mtriple=powerpcle-w64-windows-gnu -exception-model=dwarf -O2 \
; RUN:   -filetype=obj -o %t.obj < %s
; RUN: llvm-readobj -S -r %t.obj | FileCheck %s --check-prefix=OBJ

%S = type { i32, i32, i32 }
@tls = thread_local global i32 0
declare i32 @__gxx_personality_v0(...)
declare void @mayThrow()
declare void @cleanup()
declare void @g(ptr sret(%S) align 4, ptr byval(%S) align 8, i32)

; Emulated TLS is the default for this target.
; CHECK-LABEL: ..readTLS:
; CHECK:       lwz 3, .LC0@toc(2)
; CHECK-NEXT:  bl ..__emutls_get_address
; CHECK-NEXT:  nop
; CHECK-NEXT:  lwz 3, 0(3)
define i32 @readTLS() {
  %v = load i32, ptr @tls
  ret i32 %v
}

; A descriptor has no environment pointer: r11 is not loaded or used.
; CHECK-LABEL: ..callPtr:
; CHECK-NOT:   11
; CHECK:       lwz 4, 0(3)
; CHECK-NEXT:  stw 2, 4(1)
; CHECK-NEXT:  lwz 2, 4(3)
; CHECK-NEXT:  mtctr 4
; CHECK-NOT:   11
; CHECK:       bctrl
; CHECK-NEXT:  lwz 2, 4(1)
define i32 @callPtr(ptr %fp) {
  %r = call i32 %fp(i32 1)
  ret i32 %r
}

; The sret pointer is in r3, r4 is skipped, the 12-byte aggregate is in
; r5 to r7 and the next argument is in r8.
; CHECK-LABEL: ..passByVal:
; CHECK-DAG:   lwz 5, 0(3)
; CHECK-DAG:   lwz 6, 4(3)
; CHECK-DAG:   lwz 7, 8(3)
; CHECK-DAG:   li 8, 7
; CHECK:       bl ..g
; O0-LABEL:    ..passByVal:
; O0:          bl ..g
define void @passByVal(ptr %p) {
  %r = alloca %S, align 4
  call void @g(ptr sret(%S) align 4 %r, ptr byval(%S) align 8 %p, i32 7)
  ret void
}

; The callee side of the same layout: the aggregate is in r3 to r5, and
; the next argument is in r6.
; CHECK-LABEL: ..takeByVal:
; CHECK:       add 3, 5, 6
define i32 @takeByVal(ptr byval(%S) align 8 %p, i32 %x) {
  %a = getelementptr i8, ptr %p, i32 8
  %v = load i32, ptr %a
  %s = add i32 %v, %x
  ret i32 %s
}

; CHECK-LABEL: ..eh:
; CHECK:       .cfi_startproc
; CHECK-NEXT:  .cfi_personality 0, __gxx_personality_v0
; CHECK-NEXT:  .cfi_lsda 0, .Lexception0
; CHECK:       stwu 1, -72(1)
; CHECK:       .cfi_def_cfa_offset 72
; CHECK-NEXT:  .cfi_offset lr, -4
; CHECK-NEXT:  .cfi_offset r31, -12
; CHECK:       bl .._Unwind_Resume
; CHECK:       .cfi_endproc
; CHECK:       GCC_except_table4:
; CHECK:       __emutls_v.tls:
define void @eh() personality ptr @__gxx_personality_v0 {
  invoke void @mayThrow() to label %ok unwind label %lp
ok:
  ret void
lp:
  %l = landingpad { ptr, i32 } cleanup
  call void @cleanup()
  resume { ptr, i32 } %l
}

; OBJ:      Name: .eh_frame
; OBJ:      Section ({{[0-9]+}}) .eh_frame {
; OBJ-NEXT:   IMAGE_REL_PPC_ADDR32 .text
