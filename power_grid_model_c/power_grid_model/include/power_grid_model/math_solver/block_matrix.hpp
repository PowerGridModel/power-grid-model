// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

// define block matrix entry for several calculations
// the name of block matrix getter can be overwritten by sub matrix

#include "../common/common.hpp"
#include "../common/three_phase_tensor.hpp"

#include <type_traits>

namespace power_grid_model::math_solver {

template <scalar_value T, symmetry_tag sym, bool is_tensor, int n_sub_block> struct block_trait {
    static constexpr int sub_block_size = is_symmetric_v<sym> ? 1 : 3;
    static constexpr int n_row = n_sub_block * sub_block_size;
    static constexpr int n_col = is_tensor ? n_sub_block * sub_block_size : 1;

    using ArrayType = three_phase_tensor::Array<T, n_row, n_col>;
};

// zero-initialized block of a block matrix or vector, with getters for its sub-blocks
template <class T, symmetry_tag sym, bool is_tensor, int n_sub_block>
class Block : public block_trait<T, sym, is_tensor, n_sub_block>::ArrayType {
  public:
    using block_traits = block_trait<T, sym, is_tensor, n_sub_block>;
    using ArrayType = block_traits::ArrayType;
    using ArrayType::ArrayType;
    using ArrayType::operator=;

    constexpr Block() = default;
    // results of array operations
    // NOLINTNEXTLINE(google-explicit-constructor,cppcoreguidelines-explicit-constructor,misc-explicit-constructor)
    constexpr Block(ArrayType const& other) : ArrayType{other} {}

    static constexpr int sub_block_size = block_traits::sub_block_size;

    template <int r, int c>
    using GetterType = std::conditional_t<
        is_symmetric_v<sym>, T&,
        three_phase_tensor::ArrayView<T, sub_block_size, is_tensor ? sub_block_size : 1, block_traits::n_row>>;

    template <int r, int c> GetterType<r, c> get_val() {
        static_assert(r >= 0 && r < n_sub_block);
        static_assert(c >= 0 && c < (is_tensor ? n_sub_block : 1));
        if constexpr (is_symmetric_v<sym>) {
            return (*this)(r, c);
        } else {
            return this->template block<sub_block_size, is_tensor ? sub_block_size : 1>(
                r * sub_block_size, c * (is_tensor ? sub_block_size : 1));
        }
    }

    template <int r, int c, int r_size, int c_size>
    using BlockGetterType = std::conditional_t<
        r_size == 1 && c_size == 1, GetterType<r, c>,
        three_phase_tensor::ArrayView<T, r_size * sub_block_size, is_tensor ? c_size * sub_block_size : c_size,
                                      block_traits::n_row>>;

    template <int r, int c, int r_size, int c_size> BlockGetterType<r, c, r_size, c_size> get_block_val() {
        if constexpr (r_size == 1 && c_size == 1) {
            return get_val<r, c>();
        } else {
            constexpr int col_size = is_tensor ? sub_block_size : 1;
            static_assert(r >= 0 && (r + 1) * r_size <= n_sub_block);
            static_assert(c >= 0 && (c + 1) * c_size * col_size <= block_traits::n_col);
            return this->template block<r_size * sub_block_size, c_size * col_size>(r * r_size * sub_block_size,
                                                                                    c * c_size * col_size);
        }
    }

    void clear() { *this = Block{}; }
};

} // namespace power_grid_model::math_solver
