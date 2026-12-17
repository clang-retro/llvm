; RUN: llc -mtriple=ia64 -O2 < %s | FileCheck %s
; RUN: llc -mtriple=ia64 -O2 -filetype=obj < %s -o /dev/null

; A load or store and an add of its address become one post-increment
; instruction when the increment is in -256 to 255.

; CHECK-LABEL: copy8#:
; CHECK: ld8 [[V:r[0-9]+]] = [r33], 8
; CHECK: st8 [r32] = [[V]], -24
define void @copy8(ptr %d, ptr %s, i64 %n) {
entry:
  br label %loop
loop:
  %pd = phi ptr [%d, %entry], [%pd1, %loop]
  %ps = phi ptr [%s, %entry], [%ps1, %loop]
  %i = phi i64 [0, %entry], [%i1, %loop]
  %v = load i64, ptr %ps
  store i64 %v, ptr %pd
  %ps1 = getelementptr i8, ptr %ps, i64 8
  %pd1 = getelementptr i8, ptr %pd, i64 -24
  %i1 = add i64 %i, 1
  %c = icmp ult i64 %i1, %n
  br i1 %c, label %loop, label %exit
exit:
  ret void
}

; A sign-extending load gets sxt after it. FP loads and stores have the
; same forms. The largest increment is 255 and the smallest -256.
; CHECK-LABEL: forms#:
; CHECK-DAG: ld2 [[H:r[0-9]+]] = [r32], 2
; CHECK-DAG: sxt2 {{r[0-9]+}} = [[H]]
; CHECK-DAG: ldfd {{f[0-9]+}} = [r33], 255
; CHECK-DAG: stfs [r34] = {{f[0-9]+}}, -256
define i64 @forms(ptr %a, ptr %b, ptr %c, ptr %out, float %f) {
  %h = load i16, ptr %a
  %x = sext i16 %h to i64
  %a1 = getelementptr i8, ptr %a, i64 2
  store ptr %a1, ptr %out
  %d = load double, ptr %b
  %b1 = getelementptr i8, ptr %b, i64 255
  %o1 = getelementptr ptr, ptr %out, i64 1
  store ptr %b1, ptr %o1
  %o2 = getelementptr ptr, ptr %out, i64 2
  store double %d, ptr %o2
  store float %f, ptr %c
  %c1 = getelementptr i8, ptr %c, i64 -256
  %o3 = getelementptr ptr, ptr %out, i64 3
  store ptr %c1, ptr %o3
  ret i64 %x
}

; An increment out of range and a volatile access keep the add.
; CHECK-LABEL: keep#:
; CHECK: ld8 {{r[0-9]+}} = [r32]{{$}}
; CHECK: ld8 {{r[0-9]+}} = [r33]{{$}}
define i64 @keep(ptr %a, ptr %b, ptr %out) {
  %x = load i64, ptr %a
  %a1 = getelementptr i8, ptr %a, i64 256
  store ptr %a1, ptr %out
  %y = load volatile i64, ptr %b
  %b1 = getelementptr i8, ptr %b, i64 8
  %o1 = getelementptr ptr, ptr %out, i64 1
  store ptr %b1, ptr %o1
  %s = add i64 %x, %y
  ret i64 %s
}
