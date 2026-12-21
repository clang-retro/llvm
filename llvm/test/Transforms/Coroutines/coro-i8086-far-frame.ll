; Switch-ABI coroutines in the i8086 memory models. The stack is near
; (address space 0). In the compact and huge models the frame is far data
; (address space 2 or 3), so a cast of a stack alloca to the far data address
; space must become a pointer into the frame, not a far-to-near round trip.
; In the medium model a code pointer (address space 5) is larger than a data
; pointer, so the destroy pointer is at offset 4.
; RUN: rm -rf %t && split-file %s %t
; RUN: opt < %t/compact.ll -passes='module(coro-early),cgscc(coro-split),module(coro-cleanup)' -S | FileCheck %s --check-prefix=COMPACT
; RUN: opt < %t/huge.ll -passes='module(coro-early),cgscc(coro-split),module(coro-cleanup)' -S | FileCheck %s --check-prefix=HUGE
; RUN: opt < %t/medium.ll -passes='module(coro-early),cgscc(coro-split),module(coro-cleanup)' -S | FileCheck %s --check-prefix=MEDIUM
; RUN: opt < %t/medium.ll -passes='module(coro-early)' -S | FileCheck %s --check-prefix=MEDIUM-EARLY

;--- compact.ll
target datalayout = "e-m:x-p:16:16-p1:16:16-p2:32:16:16:16-pu3:32:16:16:32-p4:16:16-p5:32:16:16:16-n8:16-a:0:16-S16-P4"

; COMPACT-LABEL: define ptr addrspace(2) @f(
; COMPACT: %[[HDL:.+]] = call addrspace(4) ptr addrspace(2) @malloc(
; COMPACT: store ptr addrspace(4) @f.resume, ptr addrspace(2) %[[HDL]], align 2
; COMPACT: %[[DESTROY:.+]] = getelementptr inbounds i8, ptr addrspace(2) %[[HDL]], i16 2
; COMPACT: store ptr addrspace(4) @f.destroy, ptr addrspace(2) %[[DESTROY]], align 2
; The promise is at offset 4, after the resume and destroy pointers. Its far
; alias is the pointer into the frame.
; COMPACT: %[[PROM:.+]] = getelementptr inbounds i8, ptr addrspace(2) %[[HDL]], i16 4
; COMPACT-NEXT: %[[PALIAS:.+]] = getelementptr inbounds i8, ptr addrspace(2) %[[PROM]], i16 0
; COMPACT-NOT: addrspacecast ptr %
; COMPACT: store i16 7, ptr addrspace(2) %[[PALIAS]], align 2
; COMPACT: call addrspace(4) void @use(ptr addrspace(2) %[[PALIAS]])
; COMPACT-NOT: addrspacecast ptr %
; COMPACT: ret ptr addrspace(2) %[[HDL]]
define ptr addrspace(2) @f() addrspace(4) presplitcoroutine {
entry:
  %promise = alloca i16, align 2
  %x = alloca i16, align 2
  %promise.far = addrspacecast ptr %promise to ptr addrspace(2)
  %x.far = addrspacecast ptr %x to ptr addrspace(2)
  %id = call token @llvm.coro.id.p0(i32 2, ptr %promise, ptr null, ptr null)
  %size = call i16 @llvm.coro.size.i16()
  %alloc = call ptr addrspace(2) @malloc(i16 %size)
  %hdl = call ptr addrspace(2) @llvm.coro.begin.p2(token %id, ptr addrspace(2) %alloc)
  store i16 7, ptr addrspace(2) %promise.far, align 2
  store i16 1, ptr addrspace(2) %x.far, align 2
  call void @use(ptr addrspace(2) %promise.far)
  %0 = call i8 @llvm.coro.suspend(token none, i1 false)
  switch i8 %0, label %suspend [i8 0, label %resume
                                i8 1, label %cleanup]
resume:
  call void @use(ptr addrspace(2) %x.far)
  br label %cleanup

cleanup:
  %mem = call ptr addrspace(2) @llvm.coro.free.p2(token %id, ptr addrspace(2) %hdl)
  call void @free(ptr addrspace(2) %mem)
  br label %suspend

suspend:
  call void @llvm.coro.end.p2(ptr addrspace(2) %hdl, i1 false, token none)
  ret ptr addrspace(2) %hdl
}

; In the resume part, the far alias of x is the pointer into the frame.
; COMPACT-LABEL: define internal void @f.resume(ptr addrspace(2)
; COMPACT-NOT: addrspacecast ptr %
; COMPACT: %[[X:.+]] = getelementptr inbounds i8, ptr addrspace(2) %hdl, i16 6
; COMPACT-NOT: addrspacecast ptr %
; COMPACT: call addrspace(4) void @use(ptr addrspace(2) %[[X]])

declare token @llvm.coro.id.p0(i32, ptr, ptr, ptr)
declare i16 @llvm.coro.size.i16()
declare ptr addrspace(2) @llvm.coro.begin.p2(token, ptr addrspace(2))
declare i8 @llvm.coro.suspend(token, i1)
declare ptr addrspace(2) @llvm.coro.free.p2(token, ptr addrspace(2))
declare void @llvm.coro.end.p2(ptr addrspace(2), i1, token)
declare ptr addrspace(2) @malloc(i16)
declare void @free(ptr addrspace(2))
declare void @use(ptr addrspace(2))

;--- huge.ll
target datalayout = "e-m:x-p:16:16-p1:16:16-p2:32:16:16:16-pu3:32:16:16:32-p4:16:16-p5:32:16:16:16-n8:16-a:0:16-S16-P5"

; A huge pointer has a 32-bit index, but a stack pointer has a 16-bit index.
; The offset of an alias into the promise uses the index width of the frame.
; HUGE-LABEL: define ptr addrspace(3) @g(
; HUGE: %[[HDL:.+]] = call addrspace(5) ptr addrspace(3) @malloc(
; HUGE: %[[DESTROY:.+]] = getelementptr inbounds i8, ptr addrspace(3) %[[HDL]], i32 4
; The GEP before coro.begin makes the pass copy the promise into the frame.
; The copy uses a far pointer, not a cast of the frame to a near pointer.
; HUGE: %[[PROM:.+]] = getelementptr inbounds i8, ptr addrspace(3) %[[HDL]], i32 8
; HUGE-NOT: addrspacecast ptr addrspace(3)
; HUGE: call addrspace(5) void @llvm.memcpy.p3.p0.i64(ptr addrspace(3) align 2 %[[PROM]], ptr align 2 %promise, i64 4, i1 false)
; HUGE: %[[PROM2:.+]] = getelementptr inbounds i8, ptr addrspace(3) %[[HDL]], i32 8
; HUGE: %[[FIELD:.+]] = getelementptr inbounds i8, ptr addrspace(3) %[[PROM2]], i32 2
; HUGE: call addrspace(5) void @use(ptr addrspace(3) %[[FIELD]])
define ptr addrspace(3) @g() addrspace(5) presplitcoroutine {
entry:
  %promise = alloca [2 x i16], align 2
  %field = getelementptr inbounds i8, ptr %promise, i16 2
  %field.far = addrspacecast ptr %field to ptr addrspace(3)
  %id = call token @llvm.coro.id.p0(i32 2, ptr %promise, ptr null, ptr null)
  %size = call i32 @llvm.coro.size.i32()
  %alloc = call ptr addrspace(3) @malloc(i32 %size)
  %hdl = call ptr addrspace(3) @llvm.coro.begin.p3(token %id, ptr addrspace(3) %alloc)
  call void @use(ptr addrspace(3) %field.far)
  %0 = call i8 @llvm.coro.suspend(token none, i1 false)
  switch i8 %0, label %suspend [i8 0, label %cleanup
                                i8 1, label %cleanup]
cleanup:
  %mem = call ptr addrspace(3) @llvm.coro.free.p3(token %id, ptr addrspace(3) %hdl)
  call void @free(ptr addrspace(3) %mem)
  br label %suspend

suspend:
  call void @llvm.coro.end.p3(ptr addrspace(3) %hdl, i1 false, token none)
  ret ptr addrspace(3) %hdl
}

declare token @llvm.coro.id.p0(i32, ptr, ptr, ptr)
declare i32 @llvm.coro.size.i32()
declare ptr addrspace(3) @llvm.coro.begin.p3(token, ptr addrspace(3))
declare i8 @llvm.coro.suspend(token, i1)
declare ptr addrspace(3) @llvm.coro.free.p3(token, ptr addrspace(3))
declare void @llvm.coro.end.p3(ptr addrspace(3), i1, token)
declare ptr addrspace(3) @malloc(i32)
declare void @free(ptr addrspace(3))
declare void @use(ptr addrspace(3))

;--- medium.ll
target datalayout = "e-m:x-p:16:16-p1:16:16-p2:32:16:16:16-pu3:32:16:16:32-p4:16:16-p5:32:16:16:16-n8:16-a:0:16-S16-P5"

; MEDIUM-LABEL: define ptr @h(
; MEDIUM: %[[HDL:.+]] = call addrspace(5) ptr @malloc(
; MEDIUM: store ptr addrspace(5) @h.resume, ptr %[[HDL]], align 2
; MEDIUM: %[[DESTROY:.+]] = getelementptr inbounds i8, ptr %[[HDL]], i16 4
; MEDIUM: store ptr addrspace(5) @h.destroy, ptr %[[DESTROY]], align 2
define ptr @h() addrspace(5) presplitcoroutine {
entry:
  %id = call token @llvm.coro.id.p0(i32 2, ptr null, ptr null, ptr null)
  %size = call i16 @llvm.coro.size.i16()
  %alloc = call ptr @malloc(i16 %size)
  %hdl = call ptr @llvm.coro.begin.p0(token %id, ptr %alloc)
  %0 = call i8 @llvm.coro.suspend(token none, i1 false)
  switch i8 %0, label %suspend [i8 0, label %cleanup
                                i8 1, label %cleanup]
cleanup:
  %mem = call ptr @llvm.coro.free.p0(token %id, ptr %hdl)
  call void @free(ptr %mem)
  br label %suspend

suspend:
  call void @llvm.coro.end.p0(ptr %hdl, i1 false, token none)
  ret ptr %hdl
}

; The coroutine refers to itself through a cast to a data pointer.
; MEDIUM-EARLY: call addrspace(5) token @llvm.coro.id.p0(i32 2, ptr null, ptr addrspacecast (ptr addrspace(5) @h to ptr), ptr null)

declare token @llvm.coro.id.p0(i32, ptr, ptr, ptr)
declare i16 @llvm.coro.size.i16()
declare ptr @llvm.coro.begin.p0(token, ptr)
declare i8 @llvm.coro.suspend(token, i1)
declare ptr @llvm.coro.free.p0(token, ptr)
declare void @llvm.coro.end.p0(ptr, i1, token)
declare ptr @malloc(i16)
declare void @free(ptr)
