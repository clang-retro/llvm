; Windows NT on PowerPC: DWARF debug information in a COFF object. The
; tools resolve the SECREL and ADDR32 relocations of the DWARF sections
; (llvm-dwarfdump gives no warning), and the subprogram starts at the code
; "..f", after the function descriptor.
; RUN: llc -mtriple=powerpcle-w64-windows-gnu -filetype=obj < %s -o %t.obj
; RUN: llvm-dwarfdump --debug-info --debug-line %t.obj 2>&1 | FileCheck %s --implicit-check-not=warning

; CHECK:      DW_TAG_subprogram
; CHECK-NEXT:   DW_AT_low_pc (0x00000008)
; CHECK:      DW_AT_name ("f")
; CHECK:      0x0000000000000008 2 0 1 0 0 0 is_stmt

; Function Attrs: nounwind
define dso_local i32 @f(i32 noundef %x) local_unnamed_addr #0 !dbg !6 {
entry:
    #dbg_value(i32 %x, !11, !DIExpression(), !12)
  %call = tail call i32 @g(i32 noundef %x) #2, !dbg !13
  %add = add i32 %call, %x, !dbg !13
  ret i32 %add, !dbg !13
}

declare dso_local i32 @g(i32 noundef) local_unnamed_addr #1

attributes #0 = { nounwind "no-trapping-math"="true" "stack-protector-buffer-size"="8" "target-cpu"="601" "target-features"="+fpu,+hard-float" }
attributes #1 = { "no-trapping-math"="true" "stack-protector-buffer-size"="8" "target-cpu"="601" "target-features"="+fpu,+hard-float" }
attributes #2 = { nounwind }

!llvm.dbg.cu = !{!0}
!llvm.module.flags = !{!2, !3, !4}

!1 = !DIFile(filename: "cv.c", directory: "/tmp", checksumkind: CSK_MD5, checksum: "78c3fd21c26c46c1ac333aefae8cdd27")
!2 = !{i32 7, !"Dwarf Version", i32 4}
!3 = !{i32 2, !"Debug Info Version", i32 3}
!4 = !{i32 7, !"debug-info-assignment-tracking", i1 true}
!6 = distinct !DISubprogram(name: "f", scope: !1, file: !1, line: 2, type: !7, scopeLine: 2, flags: DIFlagPrototyped, spFlags: DISPFlagDefinition | DISPFlagOptimized, unit: !0, retainedNodes: !10)
!7 = !DISubroutineType(types: !8)
!8 = !{!9, !9}
!9 = !DIBasicType(name: "int", size: 32, encoding: DW_ATE_signed)
!10 = !{!11}
!11 = !DILocalVariable(name: "x", arg: 1, scope: !6, file: !1, line: 2, type: !9)
!12 = !DILocation(line: 0, scope: !6)
!13 = !DILocation(line: 2, scope: !6)
!0 = distinct !DICompileUnit(language: DW_LANG_C11, file: !1, producer: "clang", isOptimized: true, runtimeVersion: 0, emissionKind: FullDebug, splitDebugInlining: false, nameTableKind: None)
