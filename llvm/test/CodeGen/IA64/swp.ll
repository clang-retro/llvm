; The software pipeliner (MachinePipeliner) runs on counted loops (ar.lc and
; br.cloop). IA64RotatingExpander makes a kernel-only loop: each instruction
; is predicated by the predicate of its stage (p16 + stage), and br.ctop
; rotates the registers. Before the loop: ar.ec = number of stages, save pr,
; pr.rot = 0x10000. After the loop: clrrrb, then restore p16-p63.
; RUN: llc -mtriple=ia64 -O2 < %s | FileCheck %s
; RUN: llc -mtriple=ia64 -O2 -verify-machineinstrs < %s > /dev/null
; RUN: llc -mtriple=ia64 -O2 -ia64-rotating-regs=false < %s \
; RUN:   | FileCheck %s --check-prefix=GEN
; RUN: llc -mtriple=ia64 -O2 -ia64-pipeliner=false < %s \
; RUN:   | FileCheck %s --check-prefix=OFF
; RUN: llc -mtriple=ia64 -O2 -filetype=obj < %s | llvm-objcopy -O binary \
; RUN:   --only-section=.text - %t.bin
; RUN: od -A x -t x1 -v %t.bin | FileCheck %s --check-prefix=OBJ

; The kernel is one group: the add of an iteration and the load of the next
; iteration. The add reads the load result of the last iteration: the load
; writes the rotating register r32, and the add reads it as r33 after br.ctop
; renames it. alloc gives 8 rotating registers.
; CHECK-LABEL: sum#:
; CHECK:       alloc {{r[0-9]+}} = ar.pfs,0,{{[0-9]+}},0,8
; CHECK:       mov ar.lc = [[N:r[0-9]+]]
; CHECK:       mov ar.ec = [[EC:r[0-9]+]]
; CHECK-NEXT:  mov [[PR:r[0-9]+]] = pr
; CHECK:       mov pr.rot = 0x10000
; CHECK-NEXT:  [[KERNEL:.LBB0_[0-9]+]]:
; CHECK-NEXT:  // =>This Inner Loop Header
; CHECK-NEXT:  ;;
; CHECK-NEXT:  (p17) add [[S:r[0-9]+]] = [[S]], r33
; CHECK-NEXT:  (p16) ld8 r32 = [{{r[0-9]+}}], 8
; CHECK-NEXT:  br.ctop.sptk [[KERNEL]]
; CHECK:       ;;
; CHECK-NEXT:  clrrrb
; CHECK-NEXT:  ;;
; CHECK-NEXT:  mov pr = [[PR]], 0x10000

; The generic expander makes a prologue. The prologue takes an iteration from
; ar.lc with br.cloop, and goes to the epilogue if none is left. It does not
; use br.cexit: br.cexit also rotates the registers.
; GEN-LABEL:   sum#:
; GEN-NOT:     br.cexit
; GEN:         ld8 [[V:r[0-9]+]] = [r32], 8
; GEN-NEXT:    ;;
; GEN-NEXT:    br.cloop.sptk [[KERNEL:.LBB0_[0-9]+]]
; GEN-NEXT:    (p0) br.cond.sptk [[EPI:.LBB0_[0-9]+]]
; GEN-NEXT:    [[KERNEL]]:
; GEN:         add [[S:r[0-9]+]] = [[S]], [[V]]
; GEN-NEXT:    ld8 [[V]] = [r32], 8
; GEN-NEXT:    br.cloop.sptk [[KERNEL]]
; GEN-NEXT:    [[EPI]]:

; OFF-LABEL:   sum#:
; OFF-NOT:     br.ctop
; OFF:         ld8 {{r[0-9]+}} = [r32], 8
; OFF-NEXT:    ;;
; OFF-NEXT:    add
; OFF-NEXT:    br.cloop.sptk

; The kernel bundle at 0x60 is MMB with a stop (0x19). Slot 2 has br.ctop
; (B2, btype 7) to the same bundle.
; OBJ: 000060 39 4a 24 42 00 20 04 42 28 30 28 e0 00 00 00 40
; OBJ: 000070 11 00 00 00 01 00 00 00 00 02 00 00 00 00 10 00
define i64 @sum(ptr %a, i64 %n) {
entry:
  %c = icmp sgt i64 %n, 0
  br i1 %c, label %loop, label %exit
loop:
  %i = phi i64 [0, %entry], [%i1, %loop]
  %s = phi i64 [0, %entry], [%s1, %loop]
  %p = getelementptr i64, ptr %a, i64 %i
  %v = load i64, ptr %p
  %s1 = add i64 %s, %v
  %i1 = add i64 %i, 1
  %d = icmp eq i64 %i1, %n
  br i1 %d, label %exit, label %loop
exit:
  %r = phi i64 [0, %entry], [%s1, %loop]
  ret i64 %r
}

; The FP values are in rotating registers. A load writes f(R) at stage 0,
; and the fma reads it one iteration later as f(R+1). The sum goes into
; its first register before the loop (setf.d), and the result is in the
; register after its last one after the loop.
; CHECK-LABEL: dot#:
; CHECK:       setf.d [[S0:f[0-9]+]] = r{{[0-9]+}}
; CHECK:       mov pr.rot = 0x10000
; CHECK:       // =>This Inner Loop Header
; CHECK-NEXT:  ;;
; CHECK-NEXT:  (p16) ldfd f32 = [r32], 8
; CHECK-NEXT:  (p16) ldfd f34 = [r33], 8
; CHECK-NEXT:  (p17) fma.d f36 = f33, f35, f37
; CHECK-NEXT:  br.ctop.sptk
; CHECK:       ;;
; CHECK-NEXT:  mov f8 = f37
; CHECK-NEXT:  ;;
; CHECK-NEXT:  clrrrb
define double @dot(ptr %a, ptr %b, i64 %n) {
entry:
  %c = icmp sgt i64 %n, 0
  br i1 %c, label %loop, label %exit
loop:
  %i = phi i64 [0, %entry], [%i1, %loop]
  %s = phi double [0.0, %entry], [%s1, %loop]
  %pa = getelementptr double, ptr %a, i64 %i
  %pb = getelementptr double, ptr %b, i64 %i
  %va = load double, ptr %pa
  %vb = load double, ptr %pb
  %m = fmul contract double %va, %vb
  %s1 = fadd contract double %s, %m
  %i1 = add i64 %i, 1
  %d = icmp eq i64 %i1, %n
  br i1 %d, label %exit, label %loop
exit:
  %r = phi double [0.0, %entry], [%s1, %loop]
  ret double %r
}

; y[i] += a * x[i]: the store gets its own address (IA64SplitStoreAddress),
; so the loads of the next iteration do not wait for it. The kernel is one
; group (one cycle for each element) with 11 stages: the fma is 6 stages
; after the loads (the FP load latency), and the store 4 stages after the
; fma (the fma latency).
; CHECK-LABEL: daxpy#:
; CHECK:       mov [[Q:r[0-9]+]] = r32
; CHECK:       // =>This Inner Loop Header
; CHECK-NEXT:  ;;
; CHECK-NEXT:  (p26) stfd [[[Q]]] = f36, 8
; CHECK-NEXT:  (p16) ldfd f37 = [r33], 8
; CHECK-NEXT:  (p22) fma.d f32 = f8, f43, f50
; CHECK-NEXT:  (p16) ldfd f44 = [r32], 8
; CHECK-NEXT:  br.ctop.sptk
define void @daxpy(ptr noalias %y, ptr noalias %x, double %a, i64 %n) {
entry:
  %c = icmp sgt i64 %n, 0
  br i1 %c, label %loop, label %exit
loop:
  %i = phi i64 [0, %entry], [%i1, %loop]
  %px = getelementptr double, ptr %x, i64 %i
  %py = getelementptr double, ptr %y, i64 %i
  %vx = load double, ptr %px
  %vy = load double, ptr %py
  %m = fmul contract double %a, %vx
  %s = fadd contract double %vy, %m
  store double %s, ptr %py
  %i1 = add i64 %i, 1
  %d = icmp eq i64 %i1, %n
  br i1 %d, label %exit, label %loop
exit:
  ret void
}
