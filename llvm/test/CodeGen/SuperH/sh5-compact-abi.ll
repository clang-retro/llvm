; RUN: llc -mtriple=sh5eb-unknown-elf -mcpu=sh5 < %s | FileCheck %s --check-prefixes=CHECK,BE
; RUN: llc -mtriple=sh5el-unknown-elf -mcpu=sh5 < %s | FileCheck %s --check-prefixes=CHECK,LE

; The SH-5 32-bit ABI in SHcompact mode, as GCC 6 (sh64-elf -m5-compact)
; makes it. Each argument takes an 8-byte slot. The first eight slots are
; r2-r9. A float or a double goes in fr0-fr11 and its slot stays unused.

; The ninth and tenth integer arguments are in 8-byte stack slots: on a
; big-endian CPU, at offsets 4 and 12.
; CHECK-LABEL: many:
; BE-DAG: mov.l @(4,r15),
; BE-DAG: mov.l @(12,r15),
; LE-DAG: mov.l @(0,r15),
; LE-DAG: mov.l @(8,r15),
; CHECK: rts
; CHECK-NEXT: add {{r[0-9]+}},r2
define i32 @many(i32 %a, i32 %b, i32 %c, i32 %d, i32 %e, i32 %f, i32 %g,
                 i32 %h, i32 %i, i32 %j) {
  %s = add i32 %i, %j
  %t = add i32 %s, %a
  ret i32 %t
}

; The caller sets r2-r9 and two stack slots. r8 and r9 are not saved: they
; are argument registers. The stack stays aligned to 8 bytes.
; CHECK-LABEL: callmany:
; CHECK: sts.l pr,@-r15
; CHECK-NEXT: mov.l r10,@-r15
; CHECK-NEXT: add #-16,r15
; CHECK-DAG: mov #1,r2
; CHECK-DAG: mov #2,r3
; CHECK-DAG: mov #7,r8
; CHECK-DAG: mov #8,r9
; BE-DAG: mov.l {{r[0-9]+}},@(4,r15)
; BE-DAG: mov.l {{r[0-9]+}},@(12,r15)
; LE-DAG: mov.l {{r[0-9]+}},@r15
; LE-DAG: mov.l {{r[0-9]+}},@(8,r15)
; CHECK-DAG: jsr
declare i32 @many2(i32, i32, i32, i32, i32, i32, i32, i32, i32, i32)
define i32 @callmany() {
  %r = call i32 @many2(i32 1, i32 2, i32 3, i32 4, i32 5, i32 6, i32 7,
                       i32 8, i32 9, i32 10)
  ret i32 %r
}

; A float takes fr0 (the pair fr0-fr1), the next float takes the free fr1,
; a double takes dr2 and the last float takes fr4. The int is in slot 4
; (r6), after the slots of the four floating-point arguments.
; CHECK-LABEL: callfl:
; CHECK-DAG: mov #5,r6
; CHECK-DAG: fmov @{{r[0-9]+}},fr0
; CHECK-DAG: fmov @{{r[0-9]+}},fr1
; CHECK-DAG: fmov @{{r[0-9]+\+?}},fr2
; CHECK-DAG: fmov @{{r[0-9]+\+?}},fr3
; CHECK-DAG: fmov @{{r[0-9]+}},fr4
; CHECK-DAG: jsr
declare float @fl2(float, float, double, float, i32)
define float @callfl() {
  %r = call float @fl2(float 1.0, float 2.0, double 3.0, float 4.0, i32 5)
  ret float %r
}

; The function receives the same registers and returns the float in fr0.
; CHECK-LABEL: fl:
; CHECK-DAG: fadd fr1,fr0
; CHECK-DAG: flds fr4,fpul
; CHECK-DAG: fadd dr2,
; CHECK: rts
define float @fl(float %a, float %b, double %c, float %d) {
  %s = fadd float %a, %b
  %sd = fpext float %s to double
  %t = fadd double %sd, %c
  %dd = fpext float %d to double
  %u = fadd double %t, %dd
  %r = fptrunc double %u to float
  ret float %r
}

; Arguments after the eighth slot: a float uses fr0 and keeps its stack
; slot, so the int after it is in the second stack slot.
; CHECK-LABEL: stackfp:
; CHECK: rts
; BE-NEXT: mov.l @(12,r15),r2
; LE-NEXT: mov.l @(8,r15),r2
define i32 @stackfp(i32 %a, i32 %b, i32 %c, i32 %d, i32 %e, i32 %f, i32 %g,
                    i32 %h, float %i, i32 %j) {
  ret i32 %j
}

; A double returns in dr0. The sum uses dr0 and dr2.
; CHECK-LABEL: dsum:
; CHECK: fadd dr2,dr0
define double @dsum(double %a, double %b) {
  %s = fadd double %a, %b
  ret double %s
}

; The structure result address is in r2, and the first argument is in r3.
; CHECK-LABEL: sret:
; CHECK: mov.l r3,@r2
define void @sret(ptr sret([3 x i32]) %p, i32 %x) {
  store i32 %x, ptr %p
  ret void
}

; GCC does not use @(r0,rn) on the SH-5: the address is one register.
; CHECK-LABEL: index:
; CHECK-NOT: @(r0,
; CHECK: rts
define i32 @index(ptr %p, i32 %i) {
  %a = getelementptr i8, ptr %p, i32 %i
  %v = load i32, ptr %a
  ret i32 %v
}

; r10-r14 and fr12-fr15 are callee-saved. A value that lives across a call
; is in r10 or a higher register, not in r8 or r9.
; CHECK-LABEL: keep:
; CHECK: mov.l r10,@-r15
; CHECK-NOT: r8
; CHECK: jsr
declare void @use(i32)
define i32 @keep(i32 %x) {
  call void @use(i32 %x)
  ret i32 %x
}
