// REQUIRES: ia64-registered-target
// RUN: %clang_cc1 -triple ia64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s

// A class with a non-trivial copy constructor or destructor is passed by
// reference: the caller makes the temporary and passes its address in one
// argument slot (C++ ABI). A trivial class goes in argument slots.

struct Trivial { long a, b; };
struct NonTrivial {
  long a, b;
  NonTrivial(const NonTrivial &);
  ~NonTrivial();
};

// CHECK-LABEL: define {{.*}} @_Z7trivial7Trivial(
// CHECK-SAME: [2 x i64] %t.coerce)
long trivial(Trivial t) { return t.a + t.b; }

// CHECK-LABEL: define {{.*}} @_Z10nontrivial10NonTrivial(
// CHECK-SAME: ptr {{.*}}%n)
long nontrivial(NonTrivial n) { return n.a + n.b; }

// The slot of the address counts: the long after it is in the next slot.
// CHECK-LABEL: define {{.*}} @_Z5mixed10NonTriviall(
// CHECK-SAME: ptr {{.*}}%n, i64 noundef %x)
long mixed(NonTrivial n, long x) { return n.a + x; }
