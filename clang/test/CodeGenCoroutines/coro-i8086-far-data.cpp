// Coroutines in the i8086 memory models with far data. The stack is near
// (address space 0), but a default data pointer is far (address space 2 or
// 3). The code pointer can be near (address space 4) or far (address space 5).
// RUN: %clang_cc1 -std=c++20 -triple i8086-pc-msdos -target-abi small -emit-llvm -disable-llvm-passes %s -o - | FileCheck %s --check-prefixes=SMALL
// RUN: %clang_cc1 -std=c++20 -triple i8086-pc-msdos -target-abi compact -emit-llvm -disable-llvm-passes %s -o - | FileCheck %s --check-prefixes=COMPACT
// RUN: %clang_cc1 -std=c++20 -triple i8086-pc-msdos -target-abi huge -emit-llvm -disable-llvm-passes %s -o - | FileCheck %s --check-prefixes=HUGE
// Make sure that the IR is valid and that the coroutine passes accept it.
// RUN: %clang_cc1 -std=c++20 -triple i8086-pc-msdos -target-abi small -O1 -emit-llvm %s -o /dev/null
// RUN: %clang_cc1 -std=c++20 -triple i8086-pc-msdos -target-abi medium -O1 -emit-llvm %s -o /dev/null
// RUN: %clang_cc1 -std=c++20 -triple i8086-pc-msdos -target-abi compact -O1 -emit-llvm %s -o /dev/null
// RUN: %clang_cc1 -std=c++20 -triple i8086-pc-msdos -target-abi huge -O1 -emit-llvm %s -o /dev/null

#include "Inputs/coroutine.h"

struct gen {
  struct promise_type {
    int v;
    gen get_return_object() {
      return gen{std::coroutine_handle<promise_type>::from_promise(*this)};
    }
    std::suspend_always initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    std::suspend_always yield_value(int x) {
      v = x;
      return {};
    }
    void return_void() {}
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> h;
};

// coro.id refers to the promise alloca itself, not to a cast of it.
// The null value on the entry edge has the type of the frame pointer.
// SMALL-LABEL: define{{.*}} @_Z5countv(
// SMALL: %[[ID:.+]] = call addrspace(4) token @llvm.coro.id.p0(i32 2, ptr %__promise, ptr null, ptr null)
// SMALL: phi ptr [ null, %entry ], [ %call, %coro.alloc ]
// SMALL: call addrspace(4) void @llvm.coro.await.suspend.void.p0.p0.p4(
// COMPACT-LABEL: define{{.*}} @_Z5countv(
// COMPACT: %[[ID:.+]] = call addrspace(4) token @llvm.coro.id.p0(i32 2, ptr %__promise, ptr null, ptr null)
// COMPACT: phi ptr addrspace(2) [ null, %entry ], [ %call, %coro.alloc ]
// COMPACT: call addrspace(4) ptr addrspace(2) @llvm.coro.begin.p2(token %[[ID]],
// COMPACT: call addrspace(4) void @llvm.coro.await.suspend.void.p2.p2.p4(
// COMPACT: %[[FREE:.+]] = call addrspace(4) ptr addrspace(2) @llvm.coro.free.p2(
// COMPACT: icmp ne ptr addrspace(2) %[[FREE]], null
// HUGE-LABEL: define{{.*}} @_Z5countv(
// HUGE: %[[ID:.+]] = call addrspace(5) token @llvm.coro.id.p0(i32 2, ptr %__promise, ptr null, ptr null)
// HUGE: phi ptr addrspace(3) [ null, %entry ], [ %call, %coro.alloc ]
// HUGE: call addrspace(5) void @llvm.coro.await.suspend.void.p3.p3.p5(
gen count() {
  for (int i = 0; i < 3; i++)
    co_yield i;
}

// The alignment operand of coro.promise is i32, also when int is 16 bits.
// COMPACT-LABEL: define{{.*}} @_Z7promisePv(
// COMPACT: call addrspace(4) ptr addrspace(2) @llvm.coro.promise.p2(ptr addrspace(2) %{{.+}}, i32 2, i1 false)
void *promise(void *h) { return __builtin_coro_promise(h, 2, false); }
