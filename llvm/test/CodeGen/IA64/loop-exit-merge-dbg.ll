; RUN: llc -mtriple=ia64-unknown-linux-gnu -O2 -verify-machineinstrs < %s \
; RUN:   | FileCheck %s

; The IA-64 loop exit merge pass keeps the debug records before the branch
; of the first block, and removes the ones before the branch of the second
; block. No debug record stays after the last instruction of a block.
; CHECK-LABEL: schr#:
; CHECK:       br.wtop
target datalayout = "e-m:e-p:64:64-i64:64-f80:128-n8:16:32:64-S128"
target triple = "ia64-unknown-linux-gnu"

define noundef ptr @schr(ptr nofree noundef readonly captures(ret: address, provenance) %s, i32 noundef %c) local_unnamed_addr !dbg !18 {
entry:
    #dbg_value(ptr %s, !25, !DIExpression(), !27)
    #dbg_value(i32 %c, !26, !DIExpression(), !27)
  %0 = shl i32 %c, 24
  %conv2 = ashr exact i32 %0, 24
  %1 = load i8, ptr %s, align 1, !dbg !28
  %conv9 = sext i8 %1 to i32, !dbg !28
  %cmp10 = icmp eq i32 %conv2, %conv9, !dbg !34
  br i1 %cmp10, label %return, label %if.end, !dbg !35

if.end:                                           ; preds = %entry, %for.inc
  %2 = phi i8 [ %3, %for.inc ], [ %1, %entry ]
  %s.addr.011 = phi ptr [ %incdec.ptr, %for.inc ], [ %s, %entry ]
  %tobool.not = icmp eq i8 %2, 0, !dbg !36
    #dbg_value(ptr %s.addr.011, !25, !DIExpression(), !27)
  br i1 %tobool.not, label %return, label %for.inc, !dbg !38

for.inc:                                          ; preds = %if.end
  %incdec.ptr = getelementptr inbounds nuw i8, ptr %s.addr.011, i64 1, !dbg !39
    #dbg_value(ptr %incdec.ptr, !25, !DIExpression(), !27)
  %3 = load i8, ptr %incdec.ptr, align 1, !dbg !28
  %conv = sext i8 %3 to i32, !dbg !28
  %cmp = icmp eq i32 %conv2, %conv, !dbg !40
    #dbg_value(i8 %3, !26, !DIExpression(), !27)
  br i1 %cmp, label %return, label %if.end, !dbg !41, !llvm.loop !42

return:                                           ; preds = %for.inc, %if.end, %entry
  %retval.0 = phi ptr [ %s, %entry ], [ null, %if.end ], [ %incdec.ptr, %for.inc ], !dbg !45
  ret ptr %retval.0, !dbg !46
}


!llvm.dbg.cu = !{!0}
!llvm.module.flags = !{!5, !6, !7, !8, !9, !10, !11}

!0 = distinct !DICompileUnit(language: DW_LANG_C11, file: !1, producer: "clang", isOptimized: true, runtimeVersion: 0, emissionKind: FullDebug, retainedTypes: !2, splitDebugInlining: false, nameTableKind: None)
!1 = !DIFile(filename: "g.c", directory: "/tmp")
!2 = !{!3, !4}
!3 = !DIBasicType(name: "char", size: 8, encoding: DW_ATE_signed_char)
!4 = !DIDerivedType(tag: DW_TAG_pointer_type, baseType: !3, size: 64)
!5 = !{i32 7, !"Dwarf Version", i32 5}
!6 = !{i32 2, !"Debug Info Version", i32 3}
!7 = !{i32 2, !"debugger-tuning", !"gdb"}
!8 = !{i32 8, !"PIC Level", i32 2}
!9 = !{i32 7, !"PIE Level", i32 2}
!10 = !{i32 7, !"frame-pointer", i32 2}
!11 = !{i32 7, !"debug-info-assignment-tracking", i1 true}
!18 = distinct !DISubprogram(name: "schr", scope: !1, file: !1, line: 1, type: !19, scopeLine: 1, flags: DIFlagPrototyped | DIFlagAllCallsDescribed, spFlags: DISPFlagDefinition | DISPFlagOptimized, unit: !0, retainedNodes: !24, keyInstructions: true)
!19 = !DISubroutineType(types: !20)
!20 = !{!4, !21, !23}
!21 = !DIDerivedType(tag: DW_TAG_pointer_type, baseType: !22, size: 64)
!22 = !DIDerivedType(tag: DW_TAG_const_type, baseType: !3)
!23 = !DIBasicType(name: "int", size: 32, encoding: DW_ATE_signed)
!24 = !{!25, !26}
!25 = !DILocalVariable(name: "s", arg: 1, scope: !18, file: !1, line: 1, type: !21)
!26 = !DILocalVariable(name: "c", arg: 2, scope: !18, file: !1, line: 1, type: !23)
!27 = !DILocation(line: 0, scope: !18)
!28 = !DILocation(line: 1, column: 55, scope: !29)
!29 = distinct !DILexicalBlock(scope: !30, file: !1, line: 1, column: 55)
!30 = distinct !DILexicalBlock(scope: !31, file: !1, line: 1, column: 49)
!31 = distinct !DILexicalBlock(scope: !32, file: !1, line: 1, column: 36)
!32 = distinct !DILexicalBlock(scope: !18, file: !1, line: 1, column: 36)
!34 = !DILocation(line: 1, column: 58, scope: !29, atomGroup: 8, atomRank: 2)
!35 = !DILocation(line: 1, column: 58, scope: !29, atomGroup: 8, atomRank: 1)
!36 = !DILocation(line: 1, column: 93, scope: !37, atomGroup: 3, atomRank: 2)
!37 = distinct !DILexicalBlock(scope: !30, file: !1, line: 1, column: 92)
!38 = !DILocation(line: 1, column: 92, scope: !37, atomGroup: 3, atomRank: 1)
!39 = !DILocation(line: 1, column: 45, scope: !31, atomGroup: 5, atomRank: 2)
!40 = !DILocation(line: 1, column: 58, scope: !29, atomGroup: 1, atomRank: 2)
!41 = !DILocation(line: 1, column: 58, scope: !29, atomGroup: 1, atomRank: 1)
!42 = distinct !{!42, !43, !44}
!43 = !DILocation(line: 1, column: 36, scope: !32)
!44 = !DILocation(line: 1, column: 107, scope: !32)
!45 = !DILocation(line: 1, scope: !30, atomGroup: 2, atomRank: 1)
!46 = !DILocation(line: 1, column: 109, scope: !18, atomGroup: 7, atomRank: 1)
