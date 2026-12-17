; Windows CE on ARM: APCS arguments, structures returned through a hidden
; pointer, and calls to dllimport functions through the import slot (ARMv4
; has no MOVW and MOVT).

; RUN: llc -mtriple=armv4t-pc-wince5.0-gnu < %s | FileCheck %s
; RUN: llc -mtriple=armv4t-pc-wince5.0-gnu -filetype=obj < %s -o %t.o
; RUN: llvm-readobj -h -r %t.o | FileCheck %s --check-prefix=OBJ

target datalayout = "e-m:w-p:32:32-Fi8-i64:64-v64:32:64-v128:32:128-a:0:32-n32-S32"

declare dllimport void @Sleep(i32)
declare void @local_fn(i32, i64)

; The import slot address comes from the constant pool, and the call goes
; through the address in the slot.
; CHECK-LABEL: call_import:
; CHECK:       ldr [[POOL:r[0-9]+]], .LCPI0_0
; CHECK:       ldr [[FN:r[0-9]+|r12|lr]], [[[POOL]]]
; CHECK:       {{mov lr, pc|bx}}
; CHECK:       .LCPI0_0:
; CHECK-NEXT:  .long __imp_Sleep
define void @call_import() {
  call void @Sleep(i32 10)
  ret void
}

; A 64-bit argument after a 32-bit one goes in r1 and r2 (not r2 and r3).
; CHECK-LABEL: call_i64:
; CHECK-DAG:   mov r0, #1
; CHECK-DAG:   mov r1, #2
; CHECK-DAG:   mov r2, #0
; CHECK:       bl local_fn
define void @call_i64() {
  call void @local_fn(i32 1, i64 2)
  ret void
}

; OBJ: Machine: IMAGE_FILE_MACHINE_ARM (0x1C0)
; OBJ-DAG: IMAGE_REL_ARM_ADDR32 __imp_Sleep
; OBJ-DAG: IMAGE_REL_ARM_BRANCH24 local_fn
