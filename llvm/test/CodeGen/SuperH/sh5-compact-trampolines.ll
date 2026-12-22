; RUN: llc -mtriple=sh5eb-unknown-elf -mcpu=sh5 < %s | FileCheck %s --check-prefixes=CHECK,BE
; RUN: llc -mtriple=sh5el-unknown-elf -mcpu=sh5 < %s | FileCheck %s --check-prefixes=CHECK,LE

; The SH-5 SHcompact trampolines, as GCC 6 (sh64-elf -m5-compact) uses
; them. A 64-bit value in general registers goes through memory: the call
; trampoline (r0 = callee, r1 = cookie) loads it into the 64-bit
; registers, the incoming-argument trampoline (MACH = cookie, MACL = save
; area) stores it, and the return trampoline joins r2 and r3.

%struct.S12 = type { i32, i32, i32 }
%struct.S40 = type { [10 x i32] }

declare i64 @f(i64, i32)
declare i32 @k(ptr byval(%struct.S12) align 8)
declare i32 @vf(i32, ...)
declare void @d7(double, double, double, double, double, double, double)
declare i32 @part(i32, i32, i32, i32, i32, i32, ptr byval(%struct.S40) align 8)

; A 64-bit argument and result. The prologue calls the incoming-argument
; trampoline (r2: field 3, the address of the stored value). The function
; returns through the return trampoline with jmp @r0.
; CHECK-LABEL: ret64:
; CHECK: add #-8,r15
; CHECK-NEXT: sts.l pr,@-r15
; CHECK-NEXT: mov r15,r0
; CHECK-NEXT: add #4,r0
; CHECK-NEXT: lds r0,macl
; CHECK-NEXT: mov.l [[COOKIE:.LCPI[0-9_]+]],r0
; CHECK-NEXT: lds r0,mach
; CHECK-NEXT: mov.l [[IN:.LCPI[0-9_]+]],r0
; CHECK-NEXT: jsr @r0
; BE: mov.l @r2,r2
; LE: mov.l @(4,r2),r1
; CHECK: mov.l [[RT:.LCPI[0-9_]+]],r0
; CHECK: lds.l @r15+,pr
; CHECK-NEXT: jmp @r0
; CHECK: [[COOKIE]]:
; CHECK-NEXT: .long 1610612736
; CHECK: [[IN]]:
; CHECK-NEXT: .long ___GCC_shcompact_incoming_args
; CHECK: [[RT]]:
; CHECK-NEXT: .long ___GCC_shcompact_return_trampoline
define i64 @ret64(i64 %a, i32 %b) {
  %c = sext i32 %b to i64
  %r = add i64 %a, %c
  ret i64 %r
}

; A call with a 64-bit argument and result: cookie 0x60000001 (r2: field
; 3, bit 0: split the result). The trampoline keeps the return address in
; r10, so the caller saves r10.
; CHECK-LABEL: call64:
; CHECK: mov.l r10,@-r15
; CHECK-DAG: mov.l [[F:.LCPI[0-9_]+]],r0
; CHECK-DAG: mov.l [[COOKIE:.LCPI[0-9_]+]],r1
; CHECK-DAG: mov r15,r2
; CHECK-DAG: mov #5,r3
; CHECK: jsr
; BE: mov r3,r2
; CHECK: [[F]]:
; CHECK-NEXT: .long _f
; CHECK: ___GCC_shcompact_call_trampoline
; CHECK: [[COOKIE]]:
; CHECK-NEXT: .long 1610612737
define i32 @call64() {
  %r = call i64 @f(i64 4886718345, i32 5)
  %t = trunc i64 %r to i32
  ret i32 %t
}

; A 12-byte structure: a copy aligned to 8 bytes, r2 = its address, fields
; 2 (r2) and 3 (r3): cookie 0x4c000000.
; CHECK-LABEL: callbyval:
; CHECK: mov r15,r2
; CHECK: jsr
; CHECK: .long 1275068416
define i32 @callbyval(ptr %p) {
  %r = call i32 @k(ptr byval(%struct.S12) align 8 %p)
  ret i32 %r
}

; The callee gets the address of the stored words in r2.
; CHECK-LABEL: byval:
; CHECK: jsr @r0
; CHECK-NEXT: nop
; CHECK-NEXT: mov.l @(8,r2),r2
; CHECK: .long 1275068416
define i32 @byval(ptr byval(%struct.S12) align 8 %s) {
  %p = getelementptr %struct.S12, ptr %s, i32 0, i32 2
  %v = load i32, ptr %p
  ret i32 %v
}

; Unnamed arguments: the 64-bit integer and the double go in r3 and r4 as
; memory images (fields 3 and 3): cookie 0x0d800000.
; CHECK-LABEL: callvar:
; CHECK-DAG: mov #1,r2
; CHECK-DAG: mov #4,r5
; CHECK: jsr
; CHECK: .long 226492416
define i32 @callvar() {
  %r = call i32 (i32, ...) @vf(i32 1, i64 2, double 3.0, i32 4)
  ret i32 %r
}

; The incoming trampoline stores the unnamed r3-r9 at the top of the save
; area ("last 7 registers": cookie 14). va_list points to them: the area
; starts at r15 + 12.
; CHECK-LABEL: variadic:
; CHECK: add #-56,r15
; CHECK: mov #14,r0
; CHECK-NEXT: lds r0,mach
; CHECK: add #12,r0
; CHECK-NEXT: mov.l r0,@(4,r15)
; CHECK-NEXT: mov.l @(12,r15),r2
define i32 @variadic(i32 %n, ...) {
  %ap = alloca ptr
  call void @llvm.va_start(ptr %ap)
  %p = load ptr, ptr %ap
  %v = load i32, ptr %p
  call void @llvm.va_end(ptr %ap)
  ret i32 %v
}

; The seventh double has no FPU register: it goes in r8 as a memory image
; (field 3): cookie 0x300.
; CHECK-LABEL: calld7:
; CHECK-DAG: mov r15,r8
; CHECK-DAG: mov #3,r1
; CHECK-DAG: shll8 r1
; CHECK: jsr
define void @calld7() {
  call void @d7(double 1.0, double 2.0, double 3.0, double 4.0, double 5.0,
                double 6.0, double 7.0)
  ret void
}

; A 40-byte structure after six integers: r8 and r9 get its first 16
; bytes (fields 2 and 3: cookie 0x230), the stack gets the other 24.
; CHECK-LABEL: callpart:
; CHECK: mov.w [[COOKIE:.LCPI[0-9_]+]],r1
; CHECK: jsr
; CHECK: [[COOKIE]]:
; CHECK-NEXT: .word 560
define i32 @callpart(ptr %p) {
  %r = call i32 @part(i32 1, i32 2, i32 3, i32 4, i32 5, i32 6,
                      ptr byval(%struct.S40) align 8 %p)
  ret i32 %r
}

; The callee stores r8 and r9 just below the stack part ("last 2
; registers": cookie 4), so the structure is one block.
; CHECK-LABEL: partial:
; CHECK: add #-16,r15
; CHECK: mov #4,r0
; CHECK-NEXT: lds r0,mach
; CHECK: mov.l @(44,r15),r2
define i32 @partial(i32 %a, i32 %b, i32 %c, i32 %d, i32 %e, i32 %f,
                    ptr byval(%struct.S40) align 8 %s) {
  %p = getelementptr %struct.S40, ptr %s, i32 0, i32 0, i32 9
  %v = load i32, ptr %p
  ret i32 %v
}

declare void @llvm.va_start(ptr)
declare void @llvm.va_end(ptr)
