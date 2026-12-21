//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03, c++11, c++14, c++17, c++20

// <ranges>

// std::ranges::slide_view and std::views::slide, for each way that the
// view caches its begin or its end.

#include <ranges>

#include <algorithm>
#include <cassert>
#include <forward_list>
#include <list>
#include <vector>

#include "test_iterators.h"
#include "test_macros.h"

using VV = std::vector<std::vector<int>>;

// Collects the windows of a range of ranges into a vector of vectors.
template <class R>
constexpr VV collect(R&& r) {
  VV out;
  for (auto&& window : r) {
    std::vector<int> v;
    for (auto&& x : window)
      v.push_back(x);
    out.push_back(v);
  }
  return out;
}

// A forward view whose sentinel is not an iterator: slide caches its begin
// and has a sentinel.
struct ForwardSentinelView : std::ranges::view_base {
  int* b;
  int* e;
  constexpr ForwardSentinelView(int* first, int* last) : b(first), e(last) {}
  constexpr forward_iterator<int*> begin() const { return forward_iterator<int*>(b); }
  constexpr sentinel_wrapper<forward_iterator<int*>> end() const {
    return sentinel_wrapper<forward_iterator<int*>>(forward_iterator<int*>(e));
  }
};

constexpr bool test_caches_nothing() {
  std::vector<int> v{1, 2, 3, 4, 5};
  auto s = v | std::views::slide(3);
  static_assert(std::ranges::random_access_range<decltype(s)>);
  static_assert(std::ranges::sized_range<decltype(s)>);
  assert(s.size() == 3);
  assert((collect(s) == VV{{1, 2, 3}, {2, 3, 4}, {3, 4, 5}}));
  assert(std::ranges::equal(s[2], std::vector{3, 4, 5}));
  assert(s.end() - s.begin() == 3);
  auto it = s.begin();
  it += 2;
  assert(std::ranges::equal(*it, std::vector{3, 4, 5}));
  --it;
  assert(std::ranges::equal(*it, std::vector{2, 3, 4}));
  assert((s.begin() <=> it) < 0);

  // A window larger than the range gives no windows.
  assert(std::ranges::empty(v | std::views::slide(6)));
  assert((v | std::views::slide(6)).size() == 0);
  assert((collect(v | std::views::slide(5)) == VV{{1, 2, 3, 4, 5}}));
  assert((collect(v | std::views::slide(1)) == VV{{1}, {2}, {3}, {4}, {5}}));

  // The const view can be iterated.
  const auto cs = std::ranges::slide_view(std::views::all(v), 2);
  assert(std::ranges::distance(cs) == 4);
  return true;
}

void test_caches_last() {
  // Bidirectional and common, but not random access: end() is cached.
  std::list<int> l{1, 2, 3, 4};
  auto s = l | std::views::slide(2);
  static_assert(std::ranges::bidirectional_range<decltype(s)>);
  static_assert(std::ranges::common_range<decltype(s)>);
  assert(s.size() == 3);
  assert((collect(s) == VV{{1, 2}, {2, 3}, {3, 4}}));
  assert((collect(s | std::views::reverse) == VV{{3, 4}, {2, 3}, {1, 2}}));
  // A second call gives the same end.
  assert(s.end() == s.end());
}

void test_caches_first() {
  // Forward only: begin() is cached, and the iterator keeps the last
  // element of the window.
  std::forward_list<int> f{1, 2, 3, 4};
  auto s = f | std::views::slide(3);
  static_assert(std::ranges::forward_range<decltype(s)>);
  static_assert(std::ranges::common_range<decltype(s)>);
  assert((collect(s) == VV{{1, 2, 3}, {2, 3, 4}}));
  assert(std::ranges::distance(s) == 2);
  assert(std::ranges::empty(f | std::views::slide(5)));
}

constexpr bool test_sentinel() {
  int a[] = {1, 2, 3, 4};
  auto s  = std::ranges::slide_view(ForwardSentinelView(a, a + 4), 2);
  static_assert(!std::ranges::common_range<decltype(s)>);
  assert((collect(s) == VV{{1, 2}, {2, 3}, {3, 4}}));
  return true;
}

constexpr bool test_borrowed() {
  static_assert(std::ranges::borrowed_range<std::ranges::slide_view<std::ranges::ref_view<std::vector<int>>>>);
  static_assert(!std::ranges::borrowed_range<std::ranges::slide_view<std::ranges::owning_view<std::vector<int>>>>);
  return true;
}

int main(int, char**) {
  test_caches_nothing();
  static_assert(test_caches_nothing());
  test_caches_last();
  test_caches_first();
  test_sentinel();
  static_assert(test_sentinel());
  test_borrowed();
  return 0;
}
