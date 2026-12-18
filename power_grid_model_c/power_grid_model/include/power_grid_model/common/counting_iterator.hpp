// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "common.hpp"

#include <ranges>
#include <utility>

namespace power_grid_model {

// couting iterator
struct IdxRange : public std::ranges::iota_view<Idx, Idx> {
    using iterator = decltype(std::ranges::iota_view<Idx, Idx>{}.begin());

    using std::ranges::iota_view<Idx, Idx>::iota_view;

    // this overloads the iota_view constructor
    constexpr IdxRange(Idx stop) : std::ranges::iota_view<Idx, Idx>{Idx{0}, stop} {}
};
using IdxCount = IdxRange::iterator;

// calls f.template operator()<i>() for i in [begin, end), unrolled at compile time
// small fixed-size kernels use it to keep their values in registers, also where the compiler does not unroll loops
template <Idx begin, Idx end, class F> constexpr void unrolled_for(F const& f) {
    if constexpr (begin < end) {
        [&f]<Idx... i>(std::integer_sequence<Idx, i...>) {
            (f.template operator()<begin + i>(), ...);
        }(std::make_integer_sequence<Idx, end - begin>{});
    }
}
template <Idx end, class F> constexpr void unrolled_for(F const& f) { unrolled_for<0, end>(f); }

#if __cpp_lib_ranges_enumerate >= 20202L
using std::views::enumerate;
#else
constexpr auto enumerate(std::ranges::viewable_range auto&& range_to_enumerate) {
    return std::views::zip(IdxRange{std::ssize(range_to_enumerate)}, range_to_enumerate);
}
#endif

} // namespace power_grid_model
