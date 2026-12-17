; Windows NT on PowerPC: function descriptors, the TOC, calls, DLL imports,
; the frame layout, argument alignment, aliases, stack probes and .pdata.

; RUN: llc -mtriple=powerpcle-pc-windows-msvc -O2 < %s | FileCheck %s
; RUN: llc -mtriple=powerpcle-w64-windows-gnu -O2 < %s | FileCheck %s
; RUN: llc -mtriple=powerpcle-pc-windows-msvc -O2 -filetype=obj -o %t.obj < %s
; RUN: llvm-readobj --file-headers -r %t.obj | FileCheck %s --check-prefix=OBJ

@g = global i32 5
@ext = external global i32
@imp = external dllimport global i32
declare i32 @callee(i32)
declare dllimport i32 @MessageBoxA(ptr, ptr, ptr, i32)
declare i32 @varf(i32, ...)
declare void @use(ptr)

; A descriptor "f" (code, TOC) comes just before the code "..f".
; CHECK-LABEL: stat:
; CHECK-NEXT:  .long ..stat
; CHECK-NEXT:  .long .TOC.
; CHECK-NEXT:  ..stat:
define internal i32 @stat(i32 %x) {
  %r = add i32 %x, 1
  ret i32 %r
}

; CHECK:       .globl ..f
; CHECK:       .globl f
; CHECK-NEXT:  f:
; CHECK-NEXT:  .long ..f
; CHECK-NEXT:  .long .TOC.
; CHECK-NEXT:  ..f:
; LR goes in the word below the incoming stack pointer, in our own frame.
; The prologue stays together before the end label of the .pdata entry.
; CHECK:       mflr 0
; CHECK-NEXT:  stwu 1, -96(1)
; CHECK-NEXT:  stw 0, 92(1)
; CHECK-COUNT-7: stw {{2[5-9]|3[01]}}, {{[0-9]+}}(1)
; CHECK-NEXT:  [[PROLOG_END:\.Lprolog_end[0-9]+]]:
; Globals come from the TOC, and a dllimport global from its __imp_ entry.
; CHECK-COUNT-3: lwz {{[0-9]+}}, .LC{{[0-9]+}}@toc(2)
; Calls out of the module are followed by a nop; local calls are not.
; CHECK:       bl ..callee
; CHECK-NEXT:  nop
; CHECK-NEXT:  bl ..stat
; CHECK-NEXT:  mr
; CHECK:       bl ..MessageBoxA
; CHECK-NEXT:  nop
; Calls through a pointer save and restore the TOC.
; CHECK:       stw 2, 4(1)
; CHECK:       lwz 2, 4({{[0-9]+}})
; CHECK:       bctrl
; CHECK-NEXT:  lwz 2, 4(1)
; A double and a long long start on an even argument word: r4 is skipped.
; CHECK:       li 5, 0
; CHECK-NEXT:  lis 6, 16384
; CHECK-NEXT:  li 7, 3
; CHECK-NEXT:  li 8, 0
; CHECK:       bl ..varf
; CHECK-NEXT:  nop
; CHECK:       addi 1, 1, 96
; CHECK-NEXT:  lwz 0, -4(1)
; CHECK-NEXT:  mtlr 0
; CHECK-NEXT:  blr
; CHECK-NEXT:  [[END:\.Lfunc_table_end[0-9]+]]:
; The .pdata entry: code, end, handler, handler data, end of the prologue.
; CHECK:       .section .pdata,"dr"
; CHECK-NEXT:  .p2align 2
; CHECK-NEXT:  .long ..f
; CHECK-NEXT:  .long [[END]]
; CHECK-NEXT:  .long 0
; CHECK-NEXT:  .long 0
; CHECK-NEXT:  .long [[PROLOG_END]]
define i32 @f(i32 %a, ptr %fp) {
  %v = load i32, ptr @g
  %e = load i32, ptr @ext
  %i = load i32, ptr @imp
  %c = call i32 @callee(i32 %v)
  %s = call i32 @stat(i32 %c)
  %m = call i32 @MessageBoxA(ptr null, ptr null, ptr null, i32 0)
  %ind = call i32 %fp(i32 %a)
  %va = call i32 (i32, ...) @varf(i32 1, double 2.0, i64 3)
  %t1 = add i32 %v, %e
  %t2 = add i32 %t1, %i
  %t3 = add i32 %t2, %s
  %t4 = add i32 %t3, %m
  %t5 = add i32 %t4, %ind
  %t6 = add i32 %t5, %va
  ret i32 %t6
}

; The address of a function is the address of its descriptor.
; CHECK-LABEL: ..addr:
; CHECK:       lwz 3, .LC{{[0-9]+}}@toc(2)
; CHECK-NEXT:  blr
define ptr @addr() {
  ret ptr @callee
}

; A frame larger than a page touches each page in order.
; CHECK-LABEL: ..big:
; CHECK:       stw 0, -4(1)
; CHECK:       stwu 0, -3208(1)
; CHECK:       mtctr
; CHECK:       stwu 0, -4096(1)
; CHECK-NEXT:  bdnz
define i32 @big(i32 %x) {
  %a = alloca [40000 x i8]
  call void @use(ptr %a)
  ret i32 %x
}

; An alias of a function gets an alias of the code too.
; CHECK:      al = inl2
; CHECK-NEXT: .globl ..al
; CHECK-NEXT: ..al = ..inl2
@al = alias i32 (i32), ptr @inl2
define i32 @inl2(i32 %x) {
  ret i32 %x
}

; The TOC entries are in the section .toc.
; CHECK:      .section .toc,"dr"
; CHECK-DAG:  .long g
; CHECK-DAG:  .long __imp_imp
; CHECK-DAG:  .long ext
; CHECK-DAG:  .long callee

; OBJ:      Machine: IMAGE_FILE_MACHINE_POWERPC (0x1F0)
; OBJ:      Section (1) .text {
; OBJ-NEXT:   0x0 IMAGE_REL_PPC_ADDR32 ..stat
; OBJ-NEXT:   0x4 IMAGE_REL_PPC_ADDR32 .TOC.
; OBJ:        IMAGE_REL_PPC_TOCREL16 .toc
; OBJ:        IMAGE_REL_PPC_REL24 ..callee
; OBJ:        IMAGE_REL_PPC_REL24 ..MessageBoxA
; OBJ:      Section ({{[0-9]+}}) .toc {
; OBJ-NEXT:   0x0 IMAGE_REL_PPC_ADDR32
