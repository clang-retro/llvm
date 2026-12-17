; A debug value makes no code. Its register operand is not a read, so it must
; not add a stop: the instructions and the stops with debug information are
; the same as without the debug value.
; RUN: llc -mtriple=ia64 -O2 < %s | FileCheck %s
; RUN: llc -mtriple=ia64 -O2 < %s | sed -n -e '/^f#:/,/endp/p' \
; RUN:   | grep -E '^[[:space:]]+[a-z(;]' > %t.g.s
; RUN: sed -e '/#dbg_value/d' %s | llc -mtriple=ia64 -O2 \
; RUN:   | sed -n -e '/^f#:/,/endp/p' | grep -E '^[[:space:]]+[a-z(;]' > %t.nog.s
; RUN: diff %t.g.s %t.nog.s

; CHECK-LABEL: f#:
; CHECK:       adds [[X:r[0-9]+]] = 1, r32
; CHECK-NOT:   ;;
; CHECK:       DEBUG_VALUE: f:x <- $[[X]]
; CHECK-NOT:   ;;
; CHECK:       adds {{r[0-9]+}} = 2, r33
; CHECK-NEXT:  ;;
define i64 @f(i64 %a, i64 %b) !dbg !5 {
  %x = add i64 %a, 1, !dbg !10
    #dbg_value(i64 %x, !9, !DIExpression(), !10)
  %y = add i64 %b, 2, !dbg !10
  %r = xor i64 %x, %y, !dbg !10
  ret i64 %r, !dbg !10
}

!llvm.dbg.cu = !{!0}
!llvm.module.flags = !{!3, !4}

!0 = distinct !DICompileUnit(language: DW_LANG_C99, file: !1, producer: "t", isOptimized: true, runtimeVersion: 0, emissionKind: FullDebug)
!1 = !DIFile(filename: "t.c", directory: "/")
!3 = !{i32 2, !"Dwarf Version", i32 4}
!4 = !{i32 2, !"Debug Info Version", i32 3}
!5 = distinct !DISubprogram(name: "f", scope: !1, file: !1, line: 1, type: !6, scopeLine: 1, spFlags: DISPFlagDefinition | DISPFlagOptimized, unit: !0, retainedNodes: !8)
!6 = !DISubroutineType(types: !7)
!7 = !{null}
!8 = !{!9}
!9 = !DILocalVariable(name: "x", scope: !5, file: !1, line: 2, type: !11)
!10 = !DILocation(line: 2, column: 1, scope: !5)
!11 = !DIBasicType(name: "long", size: 64, encoding: DW_ATE_signed)
