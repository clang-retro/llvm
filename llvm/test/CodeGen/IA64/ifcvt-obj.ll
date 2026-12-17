; RUN: llc -mtriple=ia64 -O2 -filetype=obj < %s -o %t.o
; RUN: llvm-readobj -x .text %t.o | FileCheck %s

; The encoding of predicated forms: the base instruction with the predicate
; in bits 0-5. GNU objdump 2.45 shows these bundles as:
;   cmp.lt p0,p6=r34,r35 / cmp.lt p7,p0=r34,r35;;
;   (p06) st8 [r33]=r35 / (p07) st8 [r32]=r34 / mov.i ar.pfs=r36
;   (p06) ld8 r3=[r32];; / (p06) add r8=r3,r8 / mov.i ar.pfs=r35;;

; CHECK:      0x00000000 0120150a 80050010 8d0c60e0 201a01c0
; CHECK-NEXT: 0x00000010 c8008c42 98d10110 81302300 4002aa00
; CHECK-NEXT: 0x00000020 11000000 01000000 00020080 08008400
; CHECK-NEXT: 0x00000030 00000000 01000000 00020000 00000400
; CHECK-NEXT: 0x00000040 01181108 80056000 84007200 01100184
; CHECK-NEXT: 0x00000050 cb180040 18908118 20004000 3002aa00
; CHECK-NEXT: 0x00000060 11000000 01000000 00020080 08008400

define void @diamond_store(ptr %p, ptr %q, i64 %a, i64 %b) {
entry:
  %c = icmp slt i64 %a, %b
  br i1 %c, label %then, label %else
then:
  store i64 %a, ptr %p
  br label %exit
else:
  store i64 %b, ptr %q
  br label %exit
exit:
  ret void
}
define i64 @tri_fold(ptr %p, i64 %a, i64 %b) {
entry:
  %c = icmp eq i64 %a, 0
  br i1 %c, label %then, label %exit
then:
  %v = load i64, ptr %p
  %w = add i64 %v, %b
  br label %exit
exit:
  %r = phi i64 [ %w, %then ], [ %b, %entry ]
  ret i64 %r
}
