; RUN: llc -mtriple=sheb-unknown-elf -mcpu=j2 < %s | FileCheck %s

; The J2 makes the atomic operations with cas.l. There are no calls to the
; __sync or __atomic library functions.

; CHECK-NOT: jsr

; CHECK-LABEL: _cmpxchg32:
; CHECK: mov r4,r0
; CHECK-NEXT: cas.l r5,r6,@r0
; CHECK-NEXT: rts
; CHECK-NEXT: mov r6,r0
define i32 @cmpxchg32(ptr %p, i32 %old, i32 %new) {
  %r = cmpxchg ptr %p, i32 %old, i32 %new seq_cst seq_cst
  %v = extractvalue { i32, i1 } %r, 0
  ret i32 %v
}

; cas.l sets T: the success bit is movt, with no compare.
; CHECK-LABEL: _cmpxchg32_ok:
; CHECK: cas.l r5,r6,@r0
; CHECK-NEXT: rts
; CHECK-NEXT: movt r0
define i1 @cmpxchg32_ok(ptr %p, i32 %old, i32 %new) {
  %r = cmpxchg ptr %p, i32 %old, i32 %new seq_cst seq_cst
  %ok = extractvalue { i32, i1 } %r, 1
  ret i1 %ok
}

; The loop branches on the T of cas.l. The address stays in r0.
; CHECK-LABEL: _fetch_add:
; CHECK: mov.l @r4,r1
; CHECK-NEXT: mov r4,r0
; CHECK: .LBB2_1:
; CHECK: mov r1,r2
; CHECK-NEXT: add r5,r1
; CHECK-NEXT: cas.l r2,r1,@r0
; CHECK-NEXT: bf .LBB2_1
; CHECK: rts
; CHECK-NEXT: mov r1,r0
define i32 @fetch_add(ptr %p, i32 %v) {
  %r = atomicrmw add ptr %p, i32 %v seq_cst
  ret i32 %r
}

; CHECK-LABEL: _swap:
; CHECK: cas.l r2,r1,@r0
; CHECK-NEXT: bf .LBB3_1
define i32 @swap(ptr %p, i32 %v) {
  %r = atomicrmw xchg ptr %p, i32 %v seq_cst
  ret i32 %r
}

; An 8-bit compare-and-swap is a 32-bit cas.l of the aligned word, with a
; mask.
; CHECK-LABEL: _cmpxchg8:
; CHECK: mov #-4,r0
; CHECK: and r4,r0
; CHECK: .LBB4_1:
; CHECK: cas.l r7,r2,@r0
define i8 @cmpxchg8(ptr %p, i8 %old, i8 %new) {
  %r = cmpxchg ptr %p, i8 %old, i8 %new seq_cst seq_cst
  %v = extractvalue { i8, i1 } %r, 0
  ret i8 %v
}

; CHECK-LABEL: _fetch_or16:
; CHECK: .LBB5_1:
; CHECK: mov r2,r4
; CHECK-NEXT: or r3,r2
; CHECK-NEXT: cas.l r4,r2,@r0
; CHECK-NEXT: bf .LBB5_1
define i16 @fetch_or16(ptr %p, i16 %v) {
  %r = atomicrmw or ptr %p, i16 %v seq_cst
  ret i16 %r
}

; Aligned 32-bit loads and stores are atomic.
; CHECK-LABEL: _load32:
; CHECK: mov.l @r4,r0
define i32 @load32(ptr %p) {
  %v = load atomic i32, ptr %p seq_cst, align 4
  ret i32 %v
}

; CHECK-LABEL: _store32:
; CHECK: mov.l r5,@r4
define void @store32(ptr %p, i32 %v) {
  store atomic i32 %v, ptr %p seq_cst, align 4
  ret void
}
