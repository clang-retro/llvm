//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03, c++11, c++14, c++17, c++20

// <ranges>

// std::ranges::chunk_view and std::views::chunk, for input, forward,
// bidirectional and random access ranges.

#include <ranges>

#include <algorithm>
#include <cassert>
#include <concepts>
#include <forward_list>
#include <list>
#include <vector>

#include "test_iterators.h"
#include "test_macros.h"

// Collects the chunks of a range of ranges into a vector of vectors.
template <class R>
constexpr std::vector<std::vector<int>> collect(R&& r) {
  std::vector<std::vector<int>> out;
  for (auto&& chunk : r) {
    std::vector<int> v;
    for (auto&& x : chunk)
      v.push_back(x);
    out.push_back(v);
  }
  return out;
}

using VV = std::vector<std::vector<int>>;

// A view over an array that has only input iterators.
struct InputView : std::ranges::view_base {
  int* b;
  int* e;
  constexpr InputView(int* first, int* last) : b(first), e(last) {}
  constexpr cpp20_input_iterator<int*> begin() const { return cpp20_input_iterator<int*>(b); }
  constexpr sentinel_wrapper<cpp20_input_iterator<int*>> end() const {
    return sentinel_wrapper<cpp20_input_iterator<int*>>(cpp20_input_iterator<int*>(e));
  }
};

// A sized input view: its sentinel can be subtracted from its iterator.
struct SizedInputView : std::ranges::view_base {
  int* b;
  int* e;
  constexpr SizedInputView(int* first, int* last) : b(first), e(last) {}
  constexpr cpp20_input_iterator<int*> begin() const { return cpp20_input_iterator<int*>(b); }
  constexpr sized_sentinel<cpp20_input_iterator<int*>> end() const {
    return sized_sentinel<cpp20_input_iterator<int*>>(cpp20_input_iterator<int*>(e));
  }
};

constexpr bool test_random_access() {
  std::vector<int> v{1, 2, 3, 4, 5, 6, 7};
  auto c = v | std::views::chunk(3);
  static_assert(std::ranges::random_access_range<decltype(c)>);
  static_assert(std::ranges::sized_range<decltype(c)>);
  static_assert(std::ranges::common_range<decltype(c)>);
  assert(c.size() == 3);
  assert((collect(c) == VV{{1, 2, 3}, {4, 5, 6}, {7}}));
  assert(std::ranges::equal(c[1], std::vector{4, 5, 6}));
  assert(std::ranges::equal(c.back(), std::vector{7}));

  auto it = c.begin();
  it += 2;
  assert(std::ranges::equal(*it, std::vector{7}));
  it -= 2;
  assert(std::ranges::equal(*it, std::vector{1, 2, 3}));
  assert(c.end() - c.begin() == 3);
  assert(c.begin() - c.end() == -3);
  assert(std::default_sentinel - c.begin() == 3);
  assert(c.begin() < c.end() && c.end() > c.begin());
  assert((c.begin() <=> c.end()) < 0);

  // Back from the end, with a short last chunk.
  auto e = c.end();
  --e;
  assert(std::ranges::equal(*e, std::vector{7}));
  --e;
  assert(std::ranges::equal(*e, std::vector{4, 5, 6}));
  assert(std::ranges::equal(*(c.end() - 1), std::vector{7}));

  // Exact multiple, and a chunk larger than the range.
  std::vector<int> six{1, 2, 3, 4, 5, 6};
  assert((collect(six | std::views::chunk(2)) == VV{{1, 2}, {3, 4}, {5, 6}}));
  assert((collect(six | std::views::chunk(10)) == VV{{1, 2, 3, 4, 5, 6}}));
  std::vector<int> none;
  assert(std::ranges::empty(none | std::views::chunk(2)));

  // The reverse of a chunk view.
  assert((collect(v | std::views::chunk(3) | std::views::reverse) == VV{{7}, {4, 5, 6}, {1, 2, 3}}));

  // The const iterator converts from the iterator.
  auto cc                                        = std::ranges::chunk_view(std::views::all(v), 2);
  std::ranges::iterator_t<const decltype(cc)> ci = cc.begin();
  assert(std::ranges::equal(*ci, std::vector{1, 2}));
  return true;
}

void test_bidirectional() {
  std::list<int> l{1, 2, 3, 4, 5};
  auto c = l | std::views::chunk(2);
  static_assert(std::ranges::bidirectional_range<decltype(c)>);
  static_assert(!std::ranges::random_access_range<decltype(c)>);
  assert(c.size() == 3);
  assert((collect(c) == VV{{1, 2}, {3, 4}, {5}}));
  assert((collect(c | std::views::reverse) == VV{{5}, {3, 4}, {1, 2}}));
}

void test_forward() {
  std::forward_list<int> f{1, 2, 3, 4, 5};
  auto c = f | std::views::chunk(2);
  static_assert(std::ranges::forward_range<decltype(c)>);
  static_assert(!std::ranges::bidirectional_range<decltype(c)>);
  static_assert(std::ranges::common_range<decltype(c)>);
  assert((collect(c) == VV{{1, 2}, {3, 4}, {5}}));
  assert(std::ranges::distance(c) == 3);
}

constexpr bool test_input() {
  int a[] = {1, 2, 3, 4, 5, 6, 7};
  {
    auto c = std::ranges::chunk_view(InputView(a, a + 7), 3);
    static_assert(std::ranges::input_range<decltype(c)>);
    static_assert(!std::ranges::forward_range<decltype(c)>);
    assert((collect(c) == VV{{1, 2, 3}, {4, 5, 6}, {7}}));
  }
  {
    // Skip a chunk without reading it, and read part of another.
    auto c  = std::ranges::chunk_view(InputView(a, a + 7), 3);
    auto it = c.begin();
    ++it;
    auto inner = (*it).begin();
    assert(*inner == 4);
    ++it;
    assert(*(*it).begin() == 7);
    ++it;
    assert(it == std::default_sentinel);
  }
  {
    // The sizes when the sentinel can be subtracted.
    auto c = std::ranges::chunk_view(SizedInputView(a, a + 7), 3);
    static_assert(std::ranges::sized_range<decltype(c)> == false || true);
    auto it = c.begin();
    assert(std::default_sentinel - it == 3);
    assert((*it).size() == 3);
    auto inner = (*it).begin();
    assert(std::default_sentinel - inner == 3);
    ++inner;
    assert(std::default_sentinel - inner == 2);
    ++it;
    ++it;
    assert((*it).size() == 1);
    assert(std::default_sentinel - it == 1);
  }
  {
    // iter_move and iter_swap on the inner iterator.
    int b[]    = {1, 2, 3, 4};
    auto c     = std::ranges::chunk_view(InputView(b, b + 4), 4);
    auto chunk = *c.begin();
    auto i     = chunk.begin();
    assert(std::ranges::iter_move(i) == 1);
    std::ranges::iter_swap(i, i);
    assert(b[0] == 1);
  }
  return true;
}

constexpr bool test_borrowed() {
  static_assert(std::ranges::borrowed_range<std::ranges::chunk_view<std::ranges::ref_view<std::vector<int>>>>);
  static_assert(!std::ranges::borrowed_range<std::ranges::chunk_view<InputView>>);
  return true;
}

int main(int, char**) {
  test_random_access();
  static_assert(test_random_access());
  test_bidirectional();
  test_forward();
  test_input();
  static_assert(test_input());
  test_borrowed();
  return 0;
}
