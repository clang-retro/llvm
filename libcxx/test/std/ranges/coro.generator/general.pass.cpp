//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03, c++11, c++14, c++17, c++20

// <generator>

// std::generator: values, references, ranges::elements_of of a generator
// and of a range, exceptions, allocators and pmr::generator.

#include <generator>

#include <cassert>
#include <concepts>
#include <cstddef>
#include <memory>
#include <memory_resource>
#include <ranges>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "test_macros.h"

static_assert(std::ranges::input_range<std::generator<int>>);
static_assert(std::ranges::view<std::generator<int>>);
static_assert(!std::ranges::forward_range<std::generator<int>>);
static_assert(std::same_as<std::ranges::range_reference_t<std::generator<int>>, int&&>);
static_assert(std::same_as<std::ranges::range_value_t<std::generator<int>>, int>);
static_assert(std::same_as<std::generator<int>::yielded, int&&>);
static_assert(std::same_as<std::generator<const int&>::yielded, const int&>);
static_assert(std::same_as<std::ranges::range_reference_t<std::generator<int, long>>, int>);
static_assert(std::same_as<std::generator<int, long>::yielded, const int&>);
static_assert(std::same_as<std::ranges::range_value_t<std::generator<int, long>>, long>);
static_assert(!std::copy_constructible<std::generator<int>>);
static_assert(std::movable<std::generator<int>>);

// Yields first, first + 1, ..., last - 1.
std::generator<int> iota(int first, int last) {
  for (int i = first; i < last; ++i)
    co_yield i;
}

// Collects the values of a generator.
template <class G>
std::vector<int> collect(G&& g) {
  std::vector<int> out;
  for (auto&& x : g)
    out.push_back(x);
  return out;
}

// Yields the elements of two generators and of a vector.
std::generator<int> nested() {
  co_yield 0;
  co_yield std::ranges::elements_of(iota(1, 3));
  std::vector<int> v{3, 4};
  co_yield std::ranges::elements_of(v | std::views::as_rvalue);
  co_yield std::ranges::elements_of(iota(5, 5)); // empty
  co_yield 5;
}

// A tree walk: the generators nest as deep as the tree.
std::generator<int> deep(int depth) {
  co_yield depth;
  if (depth > 0)
    co_yield std::ranges::elements_of(deep(depth - 1));
}

struct Error {
  int code;
};

std::generator<int> throws_after(int n) {
  for (int i = 0; i < n; ++i)
    co_yield i;
  throw Error{n};
}

// Catches the exception of a nested generator.
std::generator<int> catches() {
  int code = -1;
  try {
    co_yield std::ranges::elements_of(throws_after(2));
  } catch (const Error& e) {
    code = e.code;
  }
  co_yield 100 + code;
}

// Yields an lvalue as an rvalue reference: the generator yields a copy.
std::generator<std::string> lvalues() {
  std::string s = "abc";
  co_yield s;
  assert(s == "abc");
  co_yield std::move(s);
}

// Yields references to the elements of a vector.
std::generator<int&> refs(std::vector<int>& v) {
  for (int& x : v)
    co_yield x;
}

static int allocations;
static int deallocations;

// An allocator that counts its calls.
template <class T>
struct CountingAllocator {
  using value_type = T;
  int id           = 0;

  CountingAllocator() = default;
  explicit CountingAllocator(int i) : id(i) {}
  template <class U>
  CountingAllocator(const CountingAllocator<U>& o) : id(o.id) {}

  T* allocate(std::size_t n) {
    ++allocations;
    return std::allocator<T>().allocate(n);
  }
  void deallocate(T* p, std::size_t n) {
    ++deallocations;
    std::allocator<T>().deallocate(p, n);
  }
  template <class U>
  bool operator==(const CountingAllocator<U>& o) const {
    return id == o.id;
  }
};

std::generator<int, void, CountingAllocator<std::byte>> counted(std::allocator_arg_t, CountingAllocator<int>, int n) {
  for (int i = 0; i < n; ++i)
    co_yield i;
}

// The allocator is type-erased: any allocator can make the frame.
std::generator<int> erased(std::allocator_arg_t, CountingAllocator<char>, int n) { co_yield n; }

std::pmr::generator<int> from_resource(std::allocator_arg_t, std::pmr::polymorphic_allocator<>, int n) {
  co_yield n;
  co_yield n + 1;
}

struct Owner {
  int base = 10;
  // A member coroutine with an allocator.
  std::generator<int> values(std::allocator_arg_t, CountingAllocator<int>) const { co_yield base; }
};

int main(int, char**) {
  assert((collect(iota(0, 4)) == std::vector{0, 1, 2, 3}));
  assert(collect(iota(3, 3)).empty());
  assert((collect(nested()) == std::vector{0, 1, 2, 3, 4, 5}));
  assert((collect(deep(4)) == std::vector{4, 3, 2, 1, 0}));
  assert((collect(catches()) == std::vector{0, 1, 102}));

  {
    // The exception of the root generator goes to the caller.
    std::vector<int> got;
    int code = -1;
    try {
      for (int x : throws_after(3))
        got.push_back(x);
    } catch (const Error& e) {
      code = e.code;
    }
    assert((got == std::vector{0, 1, 2}) && code == 3);
  }
  {
    std::vector<std::string> got;
    for (auto&& s : lvalues())
      got.push_back(s);
    assert((got == std::vector<std::string>{"abc", "abc"}));
  }
  {
    std::vector<int> v{1, 2, 3};
    for (int& x : refs(v))
      x *= 2;
    assert((v == std::vector{2, 4, 6}));
  }
  {
    // Move construction and move assignment.
    auto g1 = iota(0, 2);
    auto g2 = std::move(g1);
    g1      = iota(5, 6);
    assert((collect(g2) == std::vector{0, 1}));
    assert((collect(g1) == std::vector{5}));
  }
  {
    // A generator that is not started is destroyed.
    auto g = iota(0, 10);
    (void)g;
  }
  {
    // A generator stopped in the middle frees its nested generators.
    auto g  = nested();
    auto it = g.begin();
    ++it;
    ++it;
    assert(*it == 2);
  }
  {
    allocations = deallocations = 0;
    assert((collect(counted(std::allocator_arg, CountingAllocator<int>(1), 3)) == std::vector{0, 1, 2}));
    assert(allocations == 1 && deallocations == 1);
    assert(collect(erased(std::allocator_arg, CountingAllocator<char>(2), 7)) == std::vector{7});
    assert(allocations == 2 && deallocations == 2);
    Owner o;
    assert(collect(o.values(std::allocator_arg, CountingAllocator<int>())) == std::vector{10});
    assert(allocations == 3 && deallocations == 3);
  }
  {
    std::pmr::monotonic_buffer_resource res;
    assert((collect(from_resource(std::allocator_arg, &res, 4)) == std::vector{4, 5}));
  }
  {
    // A generator is a view: it composes with the range adaptors.
    std::vector<int> v;
    for (int x : iota(0, 10) | std::views::filter([](int i) { return i % 3 == 0; }))
      v.push_back(x);
    assert((v == std::vector{0, 3, 6, 9}));
  }
  return 0;
}
