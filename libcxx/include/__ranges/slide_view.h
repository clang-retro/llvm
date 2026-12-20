// -*- C++ -*-
//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef _LIBCPP___RANGES_SLIDE_VIEW_H
#define _LIBCPP___RANGES_SLIDE_VIEW_H

#include <__assert>
#include <__compare/three_way_comparable.h>
#include <__concepts/constructible.h>
#include <__concepts/convertible_to.h>
#include <__config>
#include <__functional/bind_back.h>
#include <__iterator/concepts.h>
#include <__iterator/default_sentinel.h>
#include <__iterator/distance.h>
#include <__iterator/iterator_traits.h>
#include <__iterator/next.h>
#include <__iterator/prev.h>
#include <__ranges/access.h>
#include <__ranges/all.h>
#include <__ranges/concepts.h>
#include <__ranges/counted.h>
#include <__ranges/enable_borrowed_range.h>
#include <__ranges/non_propagating_cache.h>
#include <__ranges/range_adaptor.h>
#include <__ranges/view_interface.h>
#include <__type_traits/make_unsigned.h>
#include <__type_traits/maybe_const.h>
#include <__utility/forward.h>
#include <__utility/move.h>

#if !defined(_LIBCPP_HAS_NO_PRAGMA_SYSTEM_HEADER)
#  pragma GCC system_header
#endif

_LIBCPP_PUSH_MACROS
#include <__undef_macros>

#if _LIBCPP_STD_VER >= 23

_LIBCPP_BEGIN_NAMESPACE_STD

namespace ranges {

// [range.slide.view]
template <class _View>
concept __slide_caches_nothing = random_access_range<_View> && sized_range<_View>;

template <class _View>
concept __slide_caches_last = !__slide_caches_nothing<_View> && bidirectional_range<_View> && common_range<_View>;

template <class _View>
concept __slide_caches_first = !__slide_caches_nothing<_View> && !__slide_caches_last<_View>;

// The member that the iterator of slide_view keeps only when its range
// caches the first window (__slide_caches_first): the iterator to the last
// element of the current window.
template <class _Iter, bool _HasLast>
struct __slide_last_element {
  _LIBCPP_HIDE_FROM_ABI __slide_last_element() = default;
  _LIBCPP_HIDE_FROM_ABI constexpr explicit __slide_last_element(_Iter) {}
};

template <class _Iter>
struct __slide_last_element<_Iter, true> {
  _Iter __last_ele_ = _Iter();

  _LIBCPP_HIDE_FROM_ABI __slide_last_element() = default;
  _LIBCPP_HIDE_FROM_ABI constexpr explicit __slide_last_element(_Iter __last) : __last_ele_(std::move(__last)) {}
};

template <forward_range _View>
  requires view<_View>
class slide_view : public view_interface<slide_view<_View>> {
  _LIBCPP_NO_UNIQUE_ADDRESS _View __base_ = _View();
  range_difference_t<_View> __n_          = 0;
  // begin() caches its result for __slide_caches_first ranges, and end()
  // for __slide_caches_last ranges, to give amortized constant time.
  _LIBCPP_NO_UNIQUE_ADDRESS __non_propagating_cache<iterator_t<_View>> __cached_;

  template <bool _Const>
  class __iterator;
  class __sentinel;

public:
  _LIBCPP_HIDE_FROM_ABI constexpr explicit slide_view(_View __base, range_difference_t<_View> __n)
      : __base_(std::move(__base)), __n_(__n) {
    _LIBCPP_ASSERT_ARGUMENT_WITHIN_DOMAIN(__n > 0, "The value of n passed to slide_view must be greater than 0");
  }

  [[nodiscard]] _LIBCPP_HIDE_FROM_ABI constexpr _View base() const&
    requires copy_constructible<_View>
  {
    return __base_;
  }

  [[nodiscard]] _LIBCPP_HIDE_FROM_ABI constexpr _View base() && { return std::move(__base_); }

  [[nodiscard]] _LIBCPP_HIDE_FROM_ABI constexpr auto begin()
    requires(!(__simple_view<_View> && __slide_caches_nothing<const _View>))
  {
    if constexpr (__slide_caches_first<_View>) {
      if (!__cached_.__has_value())
        __cached_.__emplace(ranges::next(ranges::begin(__base_), __n_ - 1, ranges::end(__base_)));
      return __iterator<false>(ranges::begin(__base_), *__cached_, __n_);
    } else {
      return __iterator<false>(ranges::begin(__base_), __n_);
    }
  }

  [[nodiscard]] _LIBCPP_HIDE_FROM_ABI constexpr auto begin() const
    requires __slide_caches_nothing<const _View>
  {
    return __iterator<true>(ranges::begin(__base_), __n_);
  }

  [[nodiscard]] _LIBCPP_HIDE_FROM_ABI constexpr auto end()
    requires(!(__simple_view<_View> && __slide_caches_nothing<const _View>))
  {
    if constexpr (__slide_caches_nothing<_View>) {
      return __iterator<false>(ranges::begin(__base_) + range_difference_t<_View>(size()), __n_);
    } else if constexpr (__slide_caches_last<_View>) {
      if (!__cached_.__has_value())
        __cached_.__emplace(ranges::prev(ranges::end(__base_), __n_ - 1, ranges::begin(__base_)));
      return __iterator<false>(*__cached_, __n_);
    } else if constexpr (common_range<_View>) {
      return __iterator<false>(ranges::end(__base_), ranges::end(__base_), __n_);
    } else {
      return __sentinel(ranges::end(__base_));
    }
  }

  [[nodiscard]] _LIBCPP_HIDE_FROM_ABI constexpr auto end() const
    requires __slide_caches_nothing<const _View>
  {
    return begin() + range_difference_t<const _View>(size());
  }

  [[nodiscard]] _LIBCPP_HIDE_FROM_ABI constexpr auto size()
    requires sized_range<_View>
  {
    return __size(ranges::distance(__base_));
  }

  [[nodiscard]] _LIBCPP_HIDE_FROM_ABI constexpr auto size() const
    requires sized_range<const _View>
  {
    return __size(ranges::distance(__base_));
  }

private:
  // The number of windows of n elements in a range of __dist elements.
  template <class _Diff>
  _LIBCPP_HIDE_FROM_ABI constexpr auto __size(_Diff __dist) const {
    auto __sz = __dist - static_cast<_Diff>(__n_) + 1;
    if (__sz < 0)
      __sz = 0;
    return std::__to_unsigned_like(__sz);
  }
};

template <class _Range>
slide_view(_Range&&, range_difference_t<_Range>) -> slide_view<views::all_t<_Range>>;

template <class _View>
inline constexpr bool enable_borrowed_range<slide_view<_View>> = enable_borrowed_range<_View>;

// [range.slide.iterator]
template <forward_range _View>
  requires view<_View>
template <bool _Const>
class slide_view<_View>::__iterator
    : private __slide_last_element<iterator_t<__maybe_const<_Const, _View>>,
                                   __slide_caches_first<__maybe_const<_Const, _View>>> {
  friend slide_view;
  friend __iterator<!_Const>;
  friend __sentinel;

  using _Base _LIBCPP_NODEBUG          = __maybe_const<_Const, _View>;
  static constexpr bool __caches_first = __slide_caches_first<_Base>;
  using _Last _LIBCPP_NODEBUG          = __slide_last_element<iterator_t<_Base>, __caches_first>;

  iterator_t<_Base> __current_   = iterator_t<_Base>();
  range_difference_t<_Base> __n_ = 0;

  _LIBCPP_HIDE_FROM_ABI constexpr __iterator(iterator_t<_Base> __current, range_difference_t<_Base> __n)
    requires(!__caches_first)
      : __current_(std::move(__current)), __n_(__n) {}

  _LIBCPP_HIDE_FROM_ABI constexpr __iterator(
      iterator_t<_Base> __current, iterator_t<_Base> __last_ele, range_difference_t<_Base> __n)
    requires __caches_first
      : _Last(std::move(__last_ele)), __current_(std::move(__current)), __n_(__n) {}

  // The iterator that compares and subtracts: the last element of the
  // window when the range caches the first window, else the first.
  _LIBCPP_HIDE_FROM_ABI constexpr const iterator_t<_Base>& __key() const {
    if constexpr (__caches_first)
      return this->__last_ele_;
    else
      return __current_;
  }

  _LIBCPP_HIDE_FROM_ABI static consteval auto __get_iterator_concept() {
    if constexpr (random_access_range<_Base>)
      return random_access_iterator_tag{};
    else if constexpr (bidirectional_range<_Base>)
      return bidirectional_iterator_tag{};
    else
      return forward_iterator_tag{};
  }

public:
  using iterator_category = input_iterator_tag;
  using iterator_concept  = decltype(__get_iterator_concept());
  using value_type        = decltype(views::counted(__current_, __n_));
  using difference_type   = range_difference_t<_Base>;

  _LIBCPP_HIDE_FROM_ABI __iterator() = default;

  _LIBCPP_HIDE_FROM_ABI constexpr __iterator(__iterator<!_Const> __i)
    requires _Const && convertible_to<iterator_t<_View>, iterator_t<_Base>>
      : __current_(std::move(__i.__current_)), __n_(__i.__n_) {}

  [[nodiscard]] _LIBCPP_HIDE_FROM_ABI constexpr auto operator*() const { return views::counted(__current_, __n_); }

  [[nodiscard]] _LIBCPP_HIDE_FROM_ABI constexpr auto operator[](difference_type __pos) const
    requires random_access_range<_Base>
  {
    return views::counted(__current_ + __pos, __n_);
  }

  _LIBCPP_HIDE_FROM_ABI constexpr __iterator& operator++() {
    __current_ = ranges::next(__current_);
    if constexpr (__caches_first)
      this->__last_ele_ = ranges::next(this->__last_ele_);
    return *this;
  }

  _LIBCPP_HIDE_FROM_ABI constexpr __iterator operator++(int) {
    auto __tmp = *this;
    ++*this;
    return __tmp;
  }

  _LIBCPP_HIDE_FROM_ABI constexpr __iterator& operator--()
    requires bidirectional_range<_Base>
  {
    __current_ = ranges::prev(__current_);
    if constexpr (__caches_first)
      this->__last_ele_ = ranges::prev(this->__last_ele_);
    return *this;
  }

  _LIBCPP_HIDE_FROM_ABI constexpr __iterator operator--(int)
    requires bidirectional_range<_Base>
  {
    auto __tmp = *this;
    --*this;
    return __tmp;
  }

  _LIBCPP_HIDE_FROM_ABI constexpr __iterator& operator+=(difference_type __x)
    requires random_access_range<_Base>
  {
    __current_ = __current_ + __x;
    if constexpr (__caches_first)
      this->__last_ele_ = this->__last_ele_ + __x;
    return *this;
  }

  _LIBCPP_HIDE_FROM_ABI constexpr __iterator& operator-=(difference_type __x)
    requires random_access_range<_Base>
  {
    return *this += -__x;
  }

  _LIBCPP_HIDE_FROM_ABI friend constexpr bool operator==(const __iterator& __x, const __iterator& __y) {
    return __x.__key() == __y.__key();
  }

  _LIBCPP_HIDE_FROM_ABI friend constexpr bool operator<(const __iterator& __x, const __iterator& __y)
    requires random_access_range<_Base>
  {
    return __x.__current_ < __y.__current_;
  }

  _LIBCPP_HIDE_FROM_ABI friend constexpr bool operator>(const __iterator& __x, const __iterator& __y)
    requires random_access_range<_Base>
  {
    return __y < __x;
  }

  _LIBCPP_HIDE_FROM_ABI friend constexpr bool operator<=(const __iterator& __x, const __iterator& __y)
    requires random_access_range<_Base>
  {
    return !(__y < __x);
  }

  _LIBCPP_HIDE_FROM_ABI friend constexpr bool operator>=(const __iterator& __x, const __iterator& __y)
    requires random_access_range<_Base>
  {
    return !(__x < __y);
  }

  _LIBCPP_HIDE_FROM_ABI friend constexpr auto operator<=>(const __iterator& __x, const __iterator& __y)
    requires random_access_range<_Base> && three_way_comparable<iterator_t<_Base>>
  {
    return __x.__current_ <=> __y.__current_;
  }

  _LIBCPP_HIDE_FROM_ABI friend constexpr __iterator operator+(const __iterator& __i, difference_type __n)
    requires random_access_range<_Base>
  {
    auto __r = __i;
    __r += __n;
    return __r;
  }

  _LIBCPP_HIDE_FROM_ABI friend constexpr __iterator operator+(difference_type __n, const __iterator& __i)
    requires random_access_range<_Base>
  {
    auto __r = __i;
    __r += __n;
    return __r;
  }

  _LIBCPP_HIDE_FROM_ABI friend constexpr __iterator operator-(const __iterator& __i, difference_type __n)
    requires random_access_range<_Base>
  {
    auto __r = __i;
    __r -= __n;
    return __r;
  }

  _LIBCPP_HIDE_FROM_ABI friend constexpr difference_type operator-(const __iterator& __x, const __iterator& __y)
    requires sized_sentinel_for<iterator_t<_Base>, iterator_t<_Base>>
  {
    return __x.__key() - __y.__key();
  }
};

// [range.slide.sentinel]
template <forward_range _View>
  requires view<_View>
class slide_view<_View>::__sentinel {
  friend slide_view;

  _LIBCPP_NO_UNIQUE_ADDRESS sentinel_t<_View> __end_ = sentinel_t<_View>();

  _LIBCPP_HIDE_FROM_ABI constexpr explicit __sentinel(sentinel_t<_View> __end) : __end_(std::move(__end)) {}

public:
  _LIBCPP_HIDE_FROM_ABI __sentinel() = default;

  _LIBCPP_HIDE_FROM_ABI friend constexpr bool operator==(const __iterator<false>& __x, const __sentinel& __y) {
    return __x.__last_ele_ == __y.__end_;
  }

  _LIBCPP_HIDE_FROM_ABI friend constexpr range_difference_t<_View>
  operator-(const __iterator<false>& __x, const __sentinel& __y)
    requires sized_sentinel_for<sentinel_t<_View>, iterator_t<_View>>
  {
    return __x.__last_ele_ - __y.__end_;
  }

  _LIBCPP_HIDE_FROM_ABI friend constexpr range_difference_t<_View>
  operator-(const __sentinel& __y, const __iterator<false>& __x)
    requires sized_sentinel_for<sentinel_t<_View>, iterator_t<_View>>
  {
    return __y.__end_ - __x.__last_ele_;
  }
};

namespace views {
namespace __slide {
struct __fn {
  template <viewable_range _Range>
  [[nodiscard]] _LIBCPP_HIDE_FROM_ABI constexpr auto operator()(_Range&& __range, range_difference_t<_Range> __n) const
      noexcept(noexcept(slide_view(std::forward<_Range>(__range), __n)))
          -> decltype(slide_view(std::forward<_Range>(__range), __n)) {
    return slide_view(std::forward<_Range>(__range), __n);
  }

  template <class _Np>
  [[nodiscard]] _LIBCPP_HIDE_FROM_ABI constexpr auto operator()(_Np&& __n) const {
    return __pipeable(std::__bind_back(*this, std::forward<_Np>(__n)));
  }
};
} // namespace __slide

inline namespace __cpo {
inline constexpr auto slide = __slide::__fn{};
} // namespace __cpo
} // namespace views

} // namespace ranges

_LIBCPP_END_NAMESPACE_STD

#endif // _LIBCPP_STD_VER >= 23

_LIBCPP_POP_MACROS

#endif // _LIBCPP___RANGES_SLIDE_VIEW_H
