; RUN: llc -mtriple=ia64 -O2 < %s | FileCheck %s

; Block placement reverses a branch condition: the compare gets the
; complement relation, and the likely block falls through. There is no
; branch over an unconditional branch.

declare void @f()
declare void @g()

; CHECK-LABEL: ints#:
; CHECK: cmp.eq p6, p0 =
; CHECK-NEXT: (p6) br.cond.spnt [[COLD:.LBB[0-9_]+]]
; CHECK-NOT: (p0) br.cond
; CHECK: br.call.sptk rp = g#
; CHECK: [[COLD]]:
; CHECK: br.call.sptk rp = f#
define void @ints(i64 %x) {
  %c = icmp ne i64 %x, 0
  br i1 %c, label %hot, label %cold, !prof !0
hot:
  call void @g()
  ret void
cold:
  call void @f()
  ret void
}

; fcmp.lt has the complement fcmp.nlt, which is true for NaN. Thus a NaN
; operand still goes to the block of the false condition.
; CHECK-LABEL: fp#:
; CHECK: fcmp.nlt p6, p0 = f8, f9
; CHECK: (p6) br.cond.spnt
define void @fp(double %a, double %b) {
  %c = fcmp olt double %a, %b
  br i1 %c, label %hot, label %cold, !prof !0
hot:
  call void @g()
  ret void
cold:
  call void @f()
  ret void
}

; A debug value of the predicate does not stop the reversal (the code is
; the same with -g), and it becomes undefined.
; CHECK-LABEL: dbg#:
; CHECK: cmp.eq p6, p0 =
; CHECK-NEXT: //DEBUG_VALUE: dbg:c <- undef
; CHECK-NEXT: (p6) br.cond.spnt
define void @dbg(i64 %x) !dbg !5 {
  %c = icmp ne i64 %x, 0
    #dbg_value(i1 %c, !9, !DIExpression(), !11)
  br i1 %c, label %hot, label %cold, !prof !0
hot:
  call void @g()
  ret void
cold:
  call void @f()
  ret void
}

!0 = !{!"branch_weights", i32 999, i32 1}
!llvm.dbg.cu = !{!1}
!llvm.module.flags = !{!3, !4}
!1 = distinct !DICompileUnit(language: DW_LANG_C11, file: !2, emissionKind: FullDebug)
!2 = !DIFile(filename: "t.c", directory: "/")
!3 = !{i32 2, !"Debug Info Version", i32 3}
!4 = !{i32 2, !"Dwarf Version", i32 4}
!5 = distinct !DISubprogram(name: "dbg", scope: !2, file: !2, line: 1, type: !6, unit: !1, spFlags: DISPFlagDefinition, retainedNodes: !8)
!6 = !DISubroutineType(types: !7)
!7 = !{null}
!8 = !{!9}
!9 = !DILocalVariable(name: "c", scope: !5, file: !2, line: 1, type: !10)
!10 = !DIBasicType(name: "_Bool", size: 8, encoding: DW_ATE_boolean)
!11 = !DILocation(line: 1, scope: !5)
