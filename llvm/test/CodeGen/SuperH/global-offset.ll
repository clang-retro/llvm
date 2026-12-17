; RUN: llc -verify-machineinstrs -mtriple=sh4-unknown-elf < %s | FileCheck %s

; Loop strength reduction makes addresses with a negative offset from a
; global. The literal pool entry holds the offset. (From picolibc
; quick_exit.)

; CHECK-LABEL: quick_exit:
; CHECK-DAG:   .long _quick_exits-4
; CHECK-DAG:   .long _quick_exits-8
; CHECK-DAG:   .long _quick_exits-12

%struct.lock = type { i8 }
%struct.quick_exit = type { ptr, ptr, i32 }

@__lock___libc_recursive_mutex = external global %struct.lock, align 1
@quick_exits = internal unnamed_addr global [32 x %struct.quick_exit] zeroinitializer, align 4

declare void @__retarget_lock_acquire_recursive(ptr)
declare void @__retarget_lock_release_recursive(ptr)
declare void @_Exit(i32)

define void @quick_exit(i32 noundef %code) local_unnamed_addr {
entry:
  br label %for.cond

for.cond:                                         ; preds = %for.cond.backedge, %entry
  tail call void @__retarget_lock_acquire_recursive(ptr noundef nonnull @__lock___libc_recursive_mutex)
  br label %for.body

for.cond1:                                        ; preds = %for.body
  %dec = add nsw i32 %i.021, -1
  %cmp.not = icmp eq i32 %i.021, 0
  br i1 %cmp.not, label %for.end.thread, label %for.body

for.end.thread:                                   ; preds = %for.cond1
  tail call void @__retarget_lock_release_recursive(ptr noundef nonnull @__lock___libc_recursive_mutex)
  tail call void @_Exit(i32 noundef %code)
  unreachable

for.body:                                         ; preds = %for.cond, %for.cond1
  %i.021 = phi i32 [ 31, %for.cond ], [ %dec, %for.cond1 ]
  %arrayidx = getelementptr inbounds nuw [12 x i8], ptr @quick_exits, i32 %i.021
  %kind2 = getelementptr inbounds nuw i8, ptr %arrayidx, i32 8
  %0 = load i32, ptr %kind2, align 4
  %cmp3.not = icmp eq i32 %0, 0
  br i1 %cmp3.not, label %for.cond1, label %for.end

for.end:                                          ; preds = %for.body
  %func.sroa.0.0.copyload = load ptr, ptr %arrayidx, align 4
  %arg7 = getelementptr inbounds nuw i8, ptr %arrayidx, i32 4
  %1 = load ptr, ptr %arg7, align 4
  tail call void @llvm.memset.p0.i32(ptr noundef nonnull align 4 dereferenceable(12) %arrayidx, i8 0, i32 12, i1 false)
  tail call void @__retarget_lock_release_recursive(ptr noundef nonnull @__lock___libc_recursive_mutex)
  switch i32 %0, label %for.cond.backedge [
    i32 2, label %sw.bb10
    i32 1, label %sw.bb9
  ]

for.cond.backedge:                                ; preds = %for.end, %sw.bb10, %sw.bb9
  br label %for.cond

sw.bb9:                                           ; preds = %for.end
  tail call void %func.sroa.0.0.copyload()
  br label %for.cond.backedge

sw.bb10:                                          ; preds = %for.end
  tail call void %func.sroa.0.0.copyload(ptr noundef %1)
  br label %for.cond.backedge
}
