// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#ifndef PGM_CXX_MODULE_PURVIEW
#include "common.hpp"
#include "counting_iterator.hpp"
#include "iterator_facade.hpp"
#include "typing.hpp"
#endif

#ifndef PGM_CXX_MODULE_PURVIEW
#include <algorithm>
#include <cassert>
#include <compare>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <tuple>
#include <type_traits>
#include <utility>
#endif

/*
A data-structure for iterating through the indptr, i.e., sparse representation of data.
Indptr can be eg: [0, 3, 6, 7]
This means that:
objects 0, 1, 2 are coupled to index 0
objects 3, 4, 5 are coupled to index 1
objects 6 is coupled to index 2

Another intuitive way to look at this for python developers is like list of lists: [[0, 1, 2], [3, 4, 5], [6]].

DenseGroupedIdxVector is a vector of element to group. I.e., [0, 1, 1, 4] would denote that [[0], [1, 2], [], [], [3]]
The input, i.e., [0, 1, 3] should be strictly increasing

*/

namespace power_grid_model {

namespace detail {
constexpr auto sparse_encode(non_owning_view_c auto element_groups, Idx num_groups) {
    IdxVector result(num_groups + 1);
    auto next_group = std::begin(element_groups);
    auto const begin = std::begin(element_groups);
    auto const end = std::end(element_groups);
    for (auto const group : IdxRange{num_groups}) {
        next_group = std::upper_bound(next_group, end, group);
        result[group + 1] = std::distance(begin, next_group);
    }
    return result;
}
constexpr auto sparse_encode(IdxVector const& element_groups, Idx num_groups) {
    return sparse_encode(by_ref(element_groups), num_groups);
}

constexpr auto sparse_decode(non_owning_view_c auto indptr) {
    auto result = IdxVector(indptr.back());
    for (Idx const group : IdxRange{static_cast<Idx>(indptr.size()) - 1}) {
        std::fill(std::begin(result) + indptr[group], std::begin(result) + indptr[group + 1], group);
    }
    return result;
}
constexpr auto sparse_decode(IdxVector const& indptr) { return sparse_decode(by_ref(indptr)); }

template <typename T, typename ElementType>
concept iterator_of = std::input_or_output_iterator<T> && requires(T const t) {
    { *t } -> std::convertible_to<std::remove_cvref_t<ElementType> const&>;
};

template <typename T, typename ElementType>
concept random_access_range_of = std::ranges::random_access_range<T> && requires(T const t) {
    { std::ranges::begin(t) } -> iterator_of<ElementType>;
    { std::ranges::end(t) } -> iterator_of<ElementType>;
};

template <typename T>
concept index_range_iterator = std::random_access_iterator<T> && requires(T const t) {
    typename T::iterator;
    { *t } -> random_access_range_of<Idx>;
};

template <typename T>
concept grouped_index_vector_type = std::default_initializable<T> && requires(T const t, Idx const idx) {
    typename T::iterator;

    { t.size() } -> std::same_as<Idx>;

    { t.begin() } -> index_range_iterator;
    { t.end() } -> index_range_iterator;
    { t.get_element_range(idx) } -> random_access_range_of<Idx>;

    { t.element_size() } -> std::same_as<Idx>;
    { t.get_group(idx) } -> std::same_as<Idx>;
};
} // namespace detail

template <typename T>
concept grouped_idx_vector_type = detail::grouped_index_vector_type<T>;

struct from_sparse_t {};
struct from_dense_t {};

inline constexpr auto from_sparse = from_sparse_t{};
inline constexpr auto from_dense = from_dense_t{};

class SparseGroupedIdxVector {
  private:
    class GroupIterator : public IteratorFacade {
      public:
        using iterator = GroupIterator;
        using const_iterator = std::add_const_t<GroupIterator>;
        using value_type = IdxRange const;
        using difference_type = Idx;
        using pointer = std::add_pointer_t<value_type>;
        using reference = std::add_lvalue_reference_t<value_type>;

        inline GroupIterator() : IteratorFacade{*this} {};
        explicit constexpr inline GroupIterator(IdxVector const& indptr, Idx group)
            : IteratorFacade{*this}, indptr_{&indptr}, group_{group} {}

        constexpr inline auto operator*() const -> reference {
            assert(indptr_ != nullptr);
            assert(0 <= group_);
            assert(group_ < std::ssize(*indptr_) - 1);

            // delaying out-of-bounds checking until dereferencing while still returning a reference type requires
            // setting this here
            latest_value_ = value_type{(*indptr_)[group_], (*indptr_)[group_ + 1]};
            return latest_value_;
        }

        friend constexpr inline std::strong_ordering operator<=>(GroupIterator const& first, GroupIterator const& second) {
            assert(first.indptr_ == second.indptr_);
            return first.group_ <=> second.group_;
        }

        constexpr inline auto operator+=(difference_type n) -> std::add_lvalue_reference_t<GroupIterator> {
            group_ += n;
            return *this;
        }

        friend inline auto operator-(GroupIterator const& first, GroupIterator const& second) -> difference_type {
            assert(first.indptr_ == second.indptr_);
            return first.group_ - second.group_;
        }

      private:
        IdxVector const* indptr_{};
        Idx group_{};
        mutable std::remove_const_t<value_type>
            latest_value_{}; // making this mutable allows us to delay out-of-bounds checks until
                             // dereferencing instead of update methods. Note that the value will be
                             // invalidated at first update
    };

    constexpr inline auto group_iterator(Idx group) const { return GroupIterator{indptr_, group}; }

  public:
    using iterator = GroupIterator;

    constexpr inline auto size() const { return static_cast<Idx>(indptr_.size()) - 1; }
    constexpr inline auto begin() const { return group_iterator(0); }
    constexpr inline auto end() const { return group_iterator(size()); }
    constexpr inline auto get_element_range(Idx group) const { return *group_iterator(group); }

    constexpr inline auto element_size() const { return indptr_.back(); }
    constexpr inline auto get_group(Idx element) const -> Idx {
        assert(element < element_size());
        return std::distance(std::begin(indptr_), std::ranges::upper_bound(indptr_, element)) - 1;
    }

    constexpr inline SparseGroupedIdxVector() : indptr_{0} {};
    explicit constexpr inline SparseGroupedIdxVector(IdxVector sparse_group_elements)
        : indptr_{sparse_group_elements.empty() ? IdxVector{0} : std::move(sparse_group_elements)} {
        assert(size() >= 0);
        assert(element_size() >= 0);
        assert(std::ranges::is_sorted(indptr_));
    }
    constexpr inline SparseGroupedIdxVector(from_sparse_t /* tag */, IdxVector sparse_group_elements)
        : SparseGroupedIdxVector{std::move(sparse_group_elements)} {}
    constexpr inline SparseGroupedIdxVector(from_dense_t /* tag */, IdxVector const& dense_group_elements, Idx num_groups)
        : SparseGroupedIdxVector{detail::sparse_encode(dense_group_elements, num_groups)} {}

  private:
    IdxVector indptr_;
};

class DenseGroupedIdxVector {
  private:
    class GroupIterator : public IteratorFacade {
        friend class IteratorFacade; // to expose increment and decrement

      public:
        using iterator = GroupIterator;
        using const_iterator = std::add_const_t<GroupIterator>;
        using value_type = IdxRange const;
        using difference_type = Idx;
        using pointer = std::add_pointer_t<value_type>;
        using reference = std::add_lvalue_reference_t<value_type>;

        inline GroupIterator() : IteratorFacade{*this} {};
        explicit constexpr inline GroupIterator(IdxVector const& dense_vector, Idx group)
            : IteratorFacade{*this},
              dense_vector_{&dense_vector},
              group_{group},
              group_range_{std::ranges::equal_range(*dense_vector_, group)} {}

        constexpr inline auto operator*() const -> reference {
            assert(dense_vector_ != nullptr);

            // delaying out-of-bounds checking until dereferencing while still returning a reference type requires
            // setting this here
            latest_value_ =
                value_type{narrow_cast<Idx>(std::distance(std::cbegin(*dense_vector_), group_range_.begin())),
                           narrow_cast<Idx>(std::distance(std::cbegin(*dense_vector_), group_range_.end()))};
            return latest_value_;
        }

        friend constexpr inline std::strong_ordering operator<=>(GroupIterator const& first, GroupIterator const& second) {
            assert(first.dense_vector_ == second.dense_vector_);
            return first.group_ <=> second.group_;
        }

        constexpr inline auto operator+=(difference_type n) -> std::add_lvalue_reference_t<GroupIterator> {
            advance(n);
            return *this;
        }
        friend inline auto operator-(GroupIterator const& first, GroupIterator const& second) -> difference_type {
            assert(first.dense_vector_ == second.dense_vector_);
            return first.group_ - second.group_;
        }

      private:
        using group_iterator = IdxVector::const_iterator;

        IdxVector const* dense_vector_{};
        Idx group_{};
        std::ranges::subrange<group_iterator> group_range_;
        mutable std::remove_const_t<value_type>
            latest_value_{}; // making this mutable allows us to delay out-of-bounds checks until
                             // dereferencing instead of update methods. Note that the value will be
                             // invalidated at first update

        constexpr inline void increment() {
            ++group_;
            group_range_ = {group_range_.end(), std::find_if(group_range_.end(), std::cend(*dense_vector_),
                                                             [group = group_](Idx value) { return value > group; })};
        }
        constexpr inline void decrement() {
            --group_;
            group_range_ = {std::find_if(std::make_reverse_iterator(group_range_.begin()), std::crend(*dense_vector_),
                                         [group = group_](Idx value) { return value < group; })
                                .base(),
                            group_range_.begin()};
        }
        constexpr inline void advance(difference_type n) {
            auto const start = n > 0 ? group_range_.end() : std::cbegin(*dense_vector_);
            auto const stop = n < 0 ? group_range_.begin() : std::cend(*dense_vector_);

            group_ += n;
            group_range_ = std::ranges::equal_range(std::ranges::subrange{start, stop}, group_);
        }
    };

    constexpr inline auto group_iterator(Idx group) const { return GroupIterator{dense_vector_, group}; }

  public:
    using iterator = GroupIterator;

    constexpr inline auto size() const { return num_groups_; }
    constexpr inline auto begin() const { return group_iterator(Idx{}); }
    constexpr inline auto end() const { return group_iterator(size()); }

    constexpr inline Idx element_size() const { return std::ssize(dense_vector_); }
    constexpr inline auto get_group(Idx element) const { return dense_vector_[element]; }
    constexpr inline auto get_element_range(Idx group) const { return *group_iterator(group); }

    inline DenseGroupedIdxVector() = default;
    constexpr explicit inline DenseGroupedIdxVector(IdxVector dense_vector, Idx num_groups)
        : num_groups_{num_groups}, dense_vector_{std::move(dense_vector)} {
        assert(size() >= 0);
        assert(element_size() >= 0);
        assert(std::ranges::is_sorted(dense_vector_));
        assert(num_groups_ >= (dense_vector_.empty() ? 0 : dense_vector_.back()));
    }
    constexpr inline DenseGroupedIdxVector(from_sparse_t /* tag */, IdxVector const& sparse_group_elements)
        : DenseGroupedIdxVector{detail::sparse_decode(sparse_group_elements),
                                std::ranges::ssize(sparse_group_elements) - 1} {}
    constexpr inline DenseGroupedIdxVector(from_dense_t /* tag */, IdxVector dense_group_elements, Idx num_groups)
        : DenseGroupedIdxVector{std::move(dense_group_elements), num_groups} {}

  private:
    Idx num_groups_{};
    IdxVector dense_vector_;
};

static_assert(grouped_idx_vector_type<SparseGroupedIdxVector>);
static_assert(grouped_idx_vector_type<DenseGroupedIdxVector>);

namespace detail {
// Equivalent of std::views::zip(IdxRange{size}, grouped_idx_vectors...).
// std::views::zip is not used because instantiating its MSVC STL implementation through C++20 modules crashes Clang.
template <grouped_idx_vector_type... GroupedIdxVectors> class EnumeratedZipSequence {
  public:
    class Iterator {
      public:
        using iterator_concept = std::forward_iterator_tag;
        using iterator_category = std::forward_iterator_tag;
        using value_type = std::tuple<Idx, std::iter_value_t<typename GroupedIdxVectors::iterator>...>;
        using reference = std::tuple<Idx, std::iter_reference_t<typename GroupedIdxVectors::iterator>...>;
        using difference_type = Idx;

        inline Iterator() = default;
        explicit constexpr inline Iterator(Idx idx, typename GroupedIdxVectors::iterator... group_iterators)
            : idx_{idx}, group_iterators_{std::move(group_iterators)...} {}

        constexpr inline reference operator*() const { return dereference(std::index_sequence_for<GroupedIdxVectors...>{}); }
        constexpr inline Iterator& operator++() {
            ++idx_;
            increment(std::index_sequence_for<GroupedIdxVectors...>{});
            return *this;
        }
        constexpr inline Iterator operator++(int) {
            Iterator result{*this};
            ++(*this);
            return result;
        }
        friend constexpr inline bool operator==(Iterator const& first, Iterator const& second) {
            return first.idx_ == second.idx_;
        }

      private:
        Idx idx_{};
        std::tuple<typename GroupedIdxVectors::iterator...> group_iterators_;

        template <std::size_t... Is> constexpr inline reference dereference(std::index_sequence<Is...> /* indices */) const {
            return reference{idx_, *std::get<Is>(group_iterators_)...};
        }
        template <std::size_t... Is> constexpr inline void increment(std::index_sequence<Is...> /* indices */) {
            (++std::get<Is>(group_iterators_), ...);
        }
    };

    explicit constexpr inline EnumeratedZipSequence(GroupedIdxVectors const&... grouped_idx_vectors)
        : grouped_idx_vectors_{&grouped_idx_vectors...} {}

    constexpr inline Iterator begin() const { return begin_impl(std::index_sequence_for<GroupedIdxVectors...>{}); }
    constexpr inline Iterator end() const { return end_impl(std::index_sequence_for<GroupedIdxVectors...>{}); }
    constexpr inline Idx size() const { return std::get<0>(grouped_idx_vectors_)->size(); }

  private:
    std::tuple<GroupedIdxVectors const*...> grouped_idx_vectors_;

    template <std::size_t... Is> constexpr inline Iterator begin_impl(std::index_sequence<Is...> /* indices */) const {
        return Iterator{Idx{}, std::get<Is>(grouped_idx_vectors_)->begin()...};
    }
    template <std::size_t... Is> constexpr inline Iterator end_impl(std::index_sequence<Is...> /* indices */) const {
        return Iterator{size(), std::get<Is>(grouped_idx_vectors_)->end()...};
    }
};
} // namespace detail

template <grouped_idx_vector_type First, grouped_idx_vector_type... Rest>
constexpr auto enumerated_zip_sequence(First const& first, Rest const&... rest) {
    if constexpr (sizeof...(rest) > 0) {
        assert(((first.size() == rest.size()) && ...));
    }
    return detail::EnumeratedZipSequence<First, Rest...>{first, rest...};
}

} // namespace power_grid_model
