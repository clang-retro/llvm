; Conditions joined by && or || use parallel compares. The first compare
; writes the predicate, and the other compares join it in the next
; instruction group.
; RUN: llc -mtriple=ia64-unknown-linux-gnu -O2 -verify-machineinstrs < %s \
; RUN:   | FileCheck %s
; RUN: llc -mtriple=ia64-unknown-linux-gnu -O2 \
; RUN:   -filetype=obj < %s -o /dev/null

; a == 0 || b == 0 || c > 5: c > 5 has no parallel form, so a predicated
; or-type compare sets p6 from it.
; CHECK-LABEL: f#:
; CHECK-DAG:   cmp.eq [[P:p[0-9]+]], p0 = 0, r32
; CHECK-DAG:   cmp.lt [[Q:p[0-9]+]], p0 = 5, r34
; CHECK:       ;;
; CHECK-DAG:   cmp.eq.or [[P]], p0 = 0, r33
; CHECK-DAG:   ([[Q]]) cmp.eq.or [[P]], p0 = r0, r0
; CHECK:       ;;
; CHECK-NEXT:  ([[P]]) mov r8 = r3
define i32 @f(i64 %a, i64 %b, i64 %c) {
  %c1 = icmp eq i64 %a, 0
  %c2 = icmp eq i64 %b, 0
  %o1 = or i1 %c1, %c2
  %c3 = icmp sgt i64 %c, 5
  %o2 = or i1 %o1, %c3
  %r = select i1 %o2, i32 1, i32 7
  ret i32 %r
}

; a < 3 && b != 9.
; CHECK-LABEL: g#:
; CHECK:       cmp.ge [[P:p[0-9]+]], p0 = 2, r32
; CHECK:       ;;
; CHECK-NEXT:  cmp.ne.and [[P]], p0 = 9, r33
define i32 @g(i64 %a, i64 %b) {
  %c1 = icmp slt i64 %a, 3
  %c2 = icmp ne i64 %b, 9
  %x = and i1 %c1, %c2
  %r = zext i1 %x to i32
  ret i32 %r
}

; a > b && c < d: no parallel form. The inverse compare c >= d clears p6.
; CHECK-LABEL: k#:
; CHECK-DAG:   cmp.gt [[P:p[0-9]+]], p0 = r32, r33
; CHECK-DAG:   cmp.ge [[Q:p[0-9]+]], p0 = r34, r35
; CHECK:       ;;
; CHECK-NEXT:  ([[Q]]) cmp.ne.and [[P]], p0 = r0, r0
define i32 @k(i64 %a, i64 %b, i64 %c, i64 %d) {
  %c1 = icmp sgt i64 %a, %b
  %c2 = icmp slt i64 %c, %d
  %x = and i1 %c1, %c2
  %r = zext i1 %x to i32
  ret i32 %r
}

; Two and-type compares and the branch on their target are in one group.
; CHECK-LABEL: o#:
; CHECK:       cmp.ne [[P:p[0-9]+]], p0 = 0, r32
; CHECK-NEXT:  ;;
; CHECK-NEXT:  cmp.ne.and [[P]], p0 = 7, r34
; CHECK-NEXT:  cmp.le.and [[P]], p0 = r0, r33
; CHECK-NEXT:  ([[P]]) br.cond
declare void @n(i64, i64, i64)
define void @o(i64 %a, i64 %b, i64 %c) {
entry:
  %c1 = icmp eq i64 %a, 0
  %c2 = icmp slt i64 %b, 0
  %o1 = or i1 %c1, %c2
  %c3 = icmp eq i64 %c, 7
  %o2 = or i1 %o1, %c3
  br i1 %o2, label %t, label %e
t:
  call void @n(i64 %a, i64 %b, i64 %c)
  br label %e
e:
  ret void
}
