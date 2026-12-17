// The Windows CE ARM ABI: APCS argument passing with 4-byte aligned 64-bit
// values, structures returned through a hidden pointer, and 8-byte aligned
// double and long long in structures.

// RUN: %clang_cc1 -triple armv4t-pc-wince5.0-gnu -emit-llvm -o - %s | FileCheck %s

// The data layout gives 64-bit values 8-byte alignment, as the structures
// have; the APCS calling convention does not use it for arguments.
// CHECK: target datalayout = "e-m:w-p:32:32-Fi8-i64:64-v64:32:64-v128:32:128-a:0:32-n32-S32"

struct small { char c; };
struct pair { char c; double d; };
struct pairll { int i; long long ll; };

// Structures have the alignment of the Microsoft compilers.
_Static_assert(sizeof(struct pair) == 16, "double is 8-byte aligned in structures");
_Static_assert(_Alignof(double) == 8, "double has 8-byte alignment");
_Static_assert(sizeof(struct pairll) == 16, "long long is 8-byte aligned in structures");
_Static_assert(sizeof(__WCHAR_TYPE__) == 2, "wchar_t is 16 bits");

// A small structure is returned through a hidden pointer too.
// CHECK: define{{.*}} void @ret_small(ptr dead_on_unwind noalias writable sret(%struct.small) align 1 %{{.*}})
struct small ret_small(void) { struct small s = {1}; return s; }

// 64-bit arguments are not aligned to an even register.
// CHECK: define{{.*}} void @take_ll(i32 noundef %{{.*}}, i64 noundef %{{.*}})
void take_ll(int a, long long b) {}

