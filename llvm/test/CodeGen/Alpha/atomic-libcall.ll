; RUN: llc -mtriple=alpha-pc-windows-gnu < %s | FileCheck %s

; The back end has no atomic instruction sequences yet. AtomicExpand turns
; each atomic operation into an __atomic library call.

; CHECK-LABEL: fetch_add:
; CHECK: bsr ra, __atomic_fetch_add_4
define i32 @fetch_add(ptr %p) {
  %r = atomicrmw add ptr %p, i32 1 seq_cst
  ret i32 %r
}

; CHECK-LABEL: load64:
; CHECK: bsr ra, __atomic_load_8
define i64 @load64(ptr %p) {
  %r = load atomic i64, ptr %p seq_cst, align 8
  ret i64 %r
}

; CHECK-LABEL: cmpxchg:
; CHECK: bsr ra, __atomic_compare_exchange_4
define i1 @cmpxchg(ptr %p, i32 %o, i32 %n) {
  %r = cmpxchg ptr %p, i32 %o, i32 %n seq_cst seq_cst
  %b = extractvalue { i32, i1 } %r, 1
  ret i1 %b
}
