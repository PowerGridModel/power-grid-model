// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#ifndef PGM_CXX_MODULE_PURVIEW
#include <compare>
#include <concepts>
#include <iterator>
#include <type_traits>
#include <utility>
#endif

namespace power_grid_model {
namespace detail {
template <typename T>
concept iterator_facadeable_c = std::integral<typename T::difference_type> && std::is_pointer_v<typename T::pointer> &&
                                std::is_lvalue_reference_v<typename T::reference> &&
                                requires(T t, std::remove_cvref_t<T> mt, std::add_const_t<T> ct,
                                         std::add_const_t<T> ct2, std::remove_cvref_t<T>::difference_type d) {
                                    typename T::value_type;
                                    { *t } -> std::same_as<typename T::reference>;
                                    { &*t } -> std::same_as<typename T::pointer>;
                                    { ct <=> ct2 } -> std::same_as<std::strong_ordering>;
                                    { mt += d } -> std::same_as<std::add_lvalue_reference_t<T>>;
                                    { ct - ct2 } -> std::same_as<typename T::difference_type>;
                                };

template <typename T, typename Int>
concept compound_assignable_c = requires(T t, Int n) {
    { t += n } -> std::same_as<std::add_lvalue_reference_t<T>>;
};
} // namespace detail

class IteratorFacade {
  public:
    using iterator_category = std::random_access_iterator_tag;

    template <typename Self> constexpr inline decltype(auto) operator->(this Self const& self) { return &(*self); }

    template <typename Self, typename Other>
        requires std::same_as<std::remove_cvref_t<Self>, std::remove_cvref_t<Other>>
    constexpr inline bool operator==(this Self const& self, Other const& other) {
        return (self <=> other) == std::strong_ordering::equivalent;
    }

    // NOLINTNEXTLINE(cert-dcl21-cpp) // pre-decrement but clang-tidy incorrectly sees this as post-decrement
    template <typename Self> constexpr inline std::add_lvalue_reference_t<Self> operator++(this Self& self) {
        if constexpr (requires { self.increment(); }) { // NOTE: IteratorFacade should be a friend class
            self.increment();
            return self;
        } else {
            return (self += 1);
        }
    }
    // NOLINTNEXTLINE(cert-dcl21-cpp) // pre-decrement but clang-tidy incorrectly sees this as post-decrement
    template <typename Self> constexpr inline std::add_lvalue_reference_t<Self> operator--(this Self& self) {
        if constexpr (requires { self.decrement(); }) { // NOTE: IteratorFacade should be a friend class
            self.decrement();
            return self;
        } else {
            return (self += -1);
        }
    }
    template <typename Self>
    constexpr inline std::remove_cvref_t<Self> operator++(this Self& self, std::integral auto /*idx*/) {
        using Result = std::remove_cvref_t<Self>;
        Result result{self};
        ++self;
        return result;
    }
    template <typename Self>
    constexpr inline std::remove_cvref_t<Self> operator--(this Self& self, std::integral auto /*idx*/) {
        using Result = std::remove_cvref_t<Self>;
        Result result{self};
        --self;
        return result;
    }
    template <typename Self>
    constexpr inline std::add_lvalue_reference_t<Self> operator-=(this Self& self, std::integral auto idx) {
        return (self += (-idx));
    }

    template <typename Self, std::integral Int>
    friend constexpr inline Self operator+(Self const& self, Int offset)
        requires std::derived_from<Self, IteratorFacade> //&& detail::iterator_facadeable_c<Self>
    {
        Self result{self};
        result += offset;
        return result;
    }
    template <typename Self, std::integral Int>
        requires std::derived_from<Self, IteratorFacade> //&& detail::iterator_facadeable_c<Self>
    friend constexpr inline Self operator+(Int offset, Self const& self) {
        return self + offset;
    }
    template <typename Self, std::integral Int>
        requires std::derived_from<Self, IteratorFacade> //&& detail::iterator_facadeable_c<Self>
    friend constexpr inline Self operator-(Self const& self, Int idx) {
        return self + (-idx);
    }

    template <typename Self> constexpr inline decltype(auto) operator[](this Self const& self, Self::difference_type idx) {
        return *(self + idx);
    }

    // prevent construction by non-derived and non-iterator-facadeable types
    inline IteratorFacade() = delete;
    template <typename Self> constexpr explicit inline IteratorFacade(Self& /*self*/) {
        // cannot be done using constraints because the type is not fully instantiated yet when the compiler
        // instantiates the constructor. Note that this is different from the other methods because those are only
        // instantiated when used.
        static_assert(std::derived_from<std::remove_cvref_t<Self>, IteratorFacade>);
        static_assert(detail::iterator_facadeable_c<std::remove_cvref_t<Self>>);
    }
};

} // namespace power_grid_model
