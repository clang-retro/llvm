; RUN: llc -mtriple=alpha-pc-windows-gnu -filetype=obj -o %t.obj %s
; RUN: llvm-readobj --codeview %t.obj | FileCheck %s

; A COFF object with a compile unit gets the CodeView compiler information,
; also without debug information. The CPU type is Alpha (0x30).

; CHECK: Machine: Alpha (0x30)

define void @f() {
  ret void
}

!llvm.dbg.cu = !{!0}
!llvm.module.flags = !{!2}

!0 = distinct !DICompileUnit(language: DW_LANG_C11, file: !1, producer: "clang", isOptimized: false, runtimeVersion: 0, emissionKind: NoDebug)
!1 = !DIFile(filename: "t.c", directory: "/")
!2 = !{i32 2, !"Debug Info Version", i32 3}
