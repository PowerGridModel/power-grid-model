// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

// Dense LU factorization with full pivoting of fixed-size blocks, used for the diagonal blocks of the sparse LU solver

#include "../common/common.hpp"
#include "../common/counting_iterator.hpp"
#include "../common/exception.hpp"
#include "../common/three_phase_tensor.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

namespace power_grid_model::math_solver {

constexpr double epsilon = std::numeric_limits<double>::epsilon();
constexpr double epsilon_perturbation = 1e-13;      // perturbation threshold
constexpr double cap_back_error_denominator = 1e-4; // denominator for cap back error
constexpr double epsilon_sqrt = 1.49011745e-8;      // sqrt(epsilon), sqrt does not have constexpr

// perturb pivot if needed
// pass the value and abs_value by reference
// it will get modified if perturbation happens
// also has_pivot_perturbation will be updated if perturbation happens
template <scalar_value Scalar>
inline void perturb_pivot_if_needed(double perturb_threshold, Scalar& value, double& abs_value,
                                    bool& has_pivot_perturbation) {
    if (abs_value < perturb_threshold) {
        Scalar const scale = (abs_value == 0.0) ? Scalar{1.0} : (value / abs_value);
        value = scale * perturb_threshold;
        has_pivot_perturbation = true;
        abs_value = perturb_threshold;
    }
}

// Triangular solve variants:
// | Side  | Factor | Traversal | Updated RHS view | Operation  | Divide by diagonal?      |
// |-------|--------|-----------|------------------|------------|--------------------------|
// | Left  | L      | Forward   | Row              | L^-1 * rhs | No; L has unit diagonal  |
// | Left  | U      | Backward  | Row              | U^-1 * rhs | Yes                      |
// | Right | L      | Backward  | Column           | rhs * L^-1 | No; L has unit diagonal  |
// | Right | U      | Forward   | Column           | rhs * U^-1 | Yes                      |
// Left-lower and left-upper solves are commonly called forward and backward substitution, respectively.
enum class TriangularSolveSide : int8_t { left, right };
enum class TriangularFactor : int8_t { lower, upper };

namespace detail {
// a column of a fixed-size array, indexed at compile time, so that it stays in registers
template <class A> using Column = std::array<typename A::Scalar, static_cast<std::size_t>(A::RowsAtCompileTime)>;
template <class A> constexpr Column<A> load_column(A const& a, Idx c) {
    Column<A> column; // NOLINT(cppcoreguidelines-pro-type-member-init)
    unrolled_for<A::RowsAtCompileTime>([&a, &column, c]<Idx r> { std::get<r>(column) = a(r, c); });
    return column;
}
template <class A> constexpr void store_column(A& a, Idx c, Column<A> const& column) {
    unrolled_for<A::RowsAtCompileTime>([&a, &column, c]<Idx r> { a(r, c) = std::get<r>(column); });
}
} // namespace detail

// Permutation matrix of a fixed size: P(i, indices[i]) = 1, so that (P * A)(i, :) = A(indices[i], :).
// The inverse indices are stored as well, so that A * P is a gather too: (A * P)(:, j) = A(:, inverse[j]).
template <int size> class Permutation {
  public:
    using Index = uint8_t;
    static_assert(size > 0 && std::in_range<Index>(size));
    using Indices = std::array<Index, size>;

    constexpr Permutation() : indices_{identity_indices()}, inverse_{identity_indices()} {}

    // The permutation that applies the row swaps (i, swaps[i]) to the rows of a matrix, in order of i.
    static constexpr Permutation from_row_swaps(Indices const& swaps) {
        Permutation p;
        p.assign_row_swaps(swaps);
        return p;
    }
    // The permutation that applies the column swaps (j, swaps[j]) to the columns of a matrix, in order of j.
    static constexpr Permutation from_column_swaps(Indices const& swaps) {
        Permutation p;
        p.assign_column_swaps(swaps);
        return p;
    }
    // in place, without temporaries: indices and inverse are built together
    constexpr void assign_row_swaps(Indices const& swaps) { assign_swaps(indices_, inverse_, swaps); }
    constexpr void assign_column_swaps(Indices const& swaps) { assign_swaps(inverse_, indices_, swaps); }

    constexpr Permutation transpose() const { return Permutation{inverse_, indices_}; }
    constexpr Indices const& indices() const { return indices_; }

    // P * A
    template <three_phase_tensor::custom_array A>
        requires(A::RowsAtCompileTime == size)
    friend constexpr auto operator*(Permutation const& p, A const& a) {
        return three_phase_tensor::Array<typename A::Scalar, size, A::ColsAtCompileTime>{
            three_phase_tensor::generate_tag, [&p, &a](Idx r, Idx c) { return a(p.indices_[r], c); }};
    }
    // A = P * A, in place: per column, gathered in registers
    template <three_phase_tensor::custom_array A>
        requires(A::RowsAtCompileTime == size)
    constexpr void permute_rows_in_place(A& a) const {
        for (Idx const c : IdxRange{A::ColsAtCompileTime}) {
            detail::Column<A> column; // NOLINT(cppcoreguidelines-pro-type-member-init)
            unrolled_for<size>([this, &a, &column, c]<Idx r> { std::get<r>(column) = a(indices_[r], c); });
            detail::store_column(a, c, column);
        }
    }
    // A = A * P, in place: per cycle of the permutation, one column is held in registers
    template <three_phase_tensor::custom_array A>
        requires(A::ColsAtCompileTime == size)
    constexpr void permute_columns_in_place(A& a) const {
        std::array<bool, size> done{};
        for (Idx const start : IdxRange{size}) {
            if (done[start] || inverse_[start] == start) {
                continue;
            }
            auto const first = detail::load_column(a, start);
            Idx col = start;
            for (Idx source = inverse_[col]; source != start; source = inverse_[col]) {
                done[col] = true;
                detail::store_column(a, col, detail::load_column(a, source));
                col = source;
            }
            done[col] = true;
            detail::store_column(a, col, first);
        }
    }
    // A * P
    template <three_phase_tensor::custom_array A>
        requires(A::ColsAtCompileTime == size)
    friend constexpr auto operator*(A const& a, Permutation const& p) {
        return three_phase_tensor::Array<typename A::Scalar, A::RowsAtCompileTime, size>{
            three_phase_tensor::generate_tag, [&p, &a](Idx r, Idx c) { return a(r, p.inverse_[c]); }};
    }

  private:
    constexpr Permutation(Indices const& indices, Indices const& inverse) : indices_{indices}, inverse_{inverse} {}

    static constexpr void assign_swaps(Indices& indices, Indices& inverse, Indices const& swaps) {
        indices = identity_indices();
        inverse = indices;
        for (Idx const i : IdxRange{size}) {
            Idx const j = swaps[i];
            Index const at_i = indices[i];
            Index const at_j = indices[j];
            indices[i] = at_j;
            indices[j] = at_i;
            inverse[at_j] = static_cast<Index>(i);
            inverse[at_i] = static_cast<Index>(j);
        }
    }

    static constexpr Indices identity_indices() {
        Indices indices{};
        for (Idx const i : IdxRange{size}) {
            indices[i] = static_cast<Index>(i);
        }
        return indices;
    }

    Indices indices_{};
    Indices inverse_{};
};

// Dense LU factorization with full pivoting, in place: L * U = P * A * Q
// The factorization follows Eigen's FullPivLU (MPL-2.0),
// https://gitlab.com/libeigen/eigen/-/blob/3.4/Eigen/src/LU/FullPivLU.h Copyright (C) 2006-2009 Benoit Jacob
// <jacob.benoit.1@gmail.com> It was modified to add the pivot perturbation.
template <rk2_tensor Matrix> class DenseLUFactor {
  public:
    using Scalar = Matrix::Scalar;
    static_assert(three_phase_tensor::custom_array<Matrix>);
    static constexpr int size = Matrix::RowsAtCompileTime;
    using PermutationType = Permutation<size>;
    using Index = PermutationType::Index;
    struct BlockPerm {
        PermutationType p;
        PermutationType q;
    };

    // factorize in place
    // put permutation in block_perm in place
    // put pivot perturbation in has_pivot_perturbation in place
    static void factorize_block_in_place(Matrix& matrix, BlockPerm& block_perm, double perturb_threshold,
                                         bool use_pivot_perturbation, bool& has_pivot_perturbation) {
        typename PermutationType::Indices row_swaps{};
        typename PermutationType::Indices col_swaps{};
        double max_pivot{};

        for (Idx const pivot : IdxRange{size}) {
            auto const [row_biggest, col_biggest, biggest_score] = find_biggest(matrix, pivot);

            // check absolute singular matrix
            if (biggest_score == 0.0 && !use_pivot_perturbation) {
                // pivot perturbation not possible, cannot proceed: identity for the remaining rows and columns
                for (Idx const remaining : IdxRange{pivot, size}) {
                    row_swaps[remaining] = static_cast<Index>(remaining);
                    col_swaps[remaining] = static_cast<Index>(remaining);
                }
                break;
            }

            // perturb pivot if needed
            double abs_pivot = std::sqrt(biggest_score);
            perturb_pivot_if_needed(perturb_threshold, matrix(row_biggest, col_biggest), abs_pivot,
                                    has_pivot_perturbation);
            max_pivot = std::max(max_pivot, abs_pivot);

            // swap rows and columns
            row_swaps[pivot] = static_cast<Index>(row_biggest);
            col_swaps[pivot] = static_cast<Index>(col_biggest);
            if (pivot != row_biggest) {
                for (Idx const c : IdxRange{size}) {
                    std::swap(matrix(pivot, c), matrix(row_biggest, c));
                }
            }
            if (pivot != col_biggest) {
                for (Idx const r : IdxRange{size}) {
                    std::swap(matrix(r, pivot), matrix(r, col_biggest));
                }
            }

            // Gaussian elimination of the bottom right corner
            Scalar const pivot_value = matrix(pivot, pivot);
            for (Idx const r : IdxRange{pivot + 1, size}) {
                matrix(r, pivot) = three_phase_tensor::divide(matrix(r, pivot), pivot_value);
            }
            // rank-1 update on whole columns: the rows up to the pivot have a zero multiplier.
            // Fixed-size, so that it vectorises without loop versioning, and the multipliers stay in registers.
            Column<size> multiplier; // NOLINT(cppcoreguidelines-pro-type-member-init)
            unrolled_for<size>([&matrix, &multiplier, pivot]<Idx r> {
                std::get<r>(multiplier) = r > pivot ? matrix(r, pivot) : Scalar{};
            });
            for (Idx const c : IdxRange{pivot + 1, size}) {
                Scalar const u = matrix(pivot, c);
                unrolled_for<size>([&matrix, &multiplier, c, u]<Idx r> {
                    matrix(r, c) -= three_phase_tensor::multiply(std::get<r>(multiplier), u);
                });
            }
        }

        block_perm.p.assign_row_swaps(row_swaps);
        block_perm.q.assign_column_swaps(col_swaps);

        // throw SparseMatrixError if the matrix is ill-conditioned
        // only check condition number if pivot perturbation is not used
        double const pivot_threshold = has_pivot_perturbation ? 0.0 : epsilon * max_pivot;
        for (Idx const pivot : IdxRange{size}) {
            if (cabs(matrix(pivot, pivot)) < pivot_threshold || !is_normal(matrix(pivot, pivot))) {
                throw SparseMatrixError{}; // can not specify error code
            }
        }
    }

    // Solve with one of the triangular factors stored in lu_matrix, in place.
    // The lower factor has an implicit unit diagonal; the upper factor has an explicit diagonal.
    // Forward substitution is left-lower solve. Backward substitution is left-upper solve.
    // RHS is an array or a view.
    // The columns being solved are local and indexed at compile time, so they stay in registers.
    template <TriangularSolveSide side, TriangularFactor factor, class RHS>
        requires three_phase_tensor::custom_array<std::remove_cvref_t<RHS>>
    // NOLINTNEXTLINE(cppcoreguidelines-missing-std-forward): written through, also for view temporaries
    static void triangular_solve_inplace(Matrix const& lu_matrix, RHS&& rhs) {
        using R = std::remove_cvref_t<RHS>;
        static_assert(std::same_as<typename R::Scalar, Scalar>);
        if constexpr (side == TriangularSolveSide::left) {
            static_assert(R::RowsAtCompileTime == size);
            // per column of rhs: the column-oriented substitution subtracts in the same order as the row-oriented one
            for (Idx const c : IdxRange{R::ColsAtCompileTime}) {
                auto x = detail::load_column(rhs, c);
                if constexpr (factor == TriangularFactor::lower) {
                    unrolled_for<size>([&lu_matrix, &x]<Idx k> {
                        unrolled_for<k + 1, size>([&lu_matrix, &x]<Idx r> {
                            std::get<r>(x) -= three_phase_tensor::multiply(lu_matrix(r, k), std::get<k>(x));
                        });
                    });
                } else {
                    unrolled_for<size>([&lu_matrix, &x]<Idx step> {
                        static constexpr Idx k = size - 1 - step; // static: MSVC needs no capture in the inner lambda
                        std::get<k>(x) = three_phase_tensor::divide(std::get<k>(x), lu_matrix(k, k));
                        unrolled_for<k>([&lu_matrix, &x]<Idx r> {
                            std::get<r>(x) -= three_phase_tensor::multiply(lu_matrix(r, k), std::get<k>(x));
                        });
                    });
                }
                detail::store_column(rhs, c, x);
            }
        } else {
            static_assert(R::ColsAtCompileTime == size);
            constexpr Idx rows = R::RowsAtCompileTime;
            static constexpr bool forward = factor == TriangularFactor::upper;
            for (Idx const step : IdxRange{size}) {
                Idx const c = forward ? step : size - 1 - step;
                auto x = detail::load_column(rhs, c);
                for (Idx const previous_step : IdxRange{step}) {
                    Idx const k = forward ? previous_step : size - 1 - previous_step;
                    Scalar const factor_value = lu_matrix(k, c);
                    unrolled_for<rows>([&rhs, &x, k, factor_value]<Idx r> {
                        std::get<r>(x) -= three_phase_tensor::multiply(rhs(r, k), factor_value);
                    });
                }
                if constexpr (factor == TriangularFactor::upper) {
                    // Multiply by the reciprocal: no division per coefficient. Precondition: a normal diagonal, as
                    // factorize_block_in_place guarantees (it throws otherwise), so the reciprocal is finite. The
                    // product then overflows only where the modulus of the quotient is at or within rounding of the
                    // double range (complex: also if its parts are finite). Not supported: the factorization squares
                    // moduli (pivot search), so values are meant to stay far below that.
                    assert(is_normal(lu_matrix(c, c)));
                    Scalar const inverse_diagonal = three_phase_tensor::divide(Scalar{1.0}, lu_matrix(c, c));
                    unrolled_for<rows>([&x, inverse_diagonal]<Idx r> {
                        std::get<r>(x) = three_phase_tensor::multiply(std::get<r>(x), inverse_diagonal);
                    });
                }
                detail::store_column(rhs, c, x);
            }
        }
    }

    // given the factorized block satisfies L * U = P * A * Q
    // compute the inverse of the factorized L * U * X = I
    // returns X = (L * U)^-1 = (P * A * Q)^-1
    static Matrix inverse_factorized_block(Matrix const& lu_matrix) {
        Matrix inverse = Matrix::Identity();
        triangular_solve_inplace<TriangularSolveSide::left, TriangularFactor::lower>(lu_matrix, inverse);
        triangular_solve_inplace<TriangularSolveSide::left, TriangularFactor::upper>(lu_matrix, inverse);
        return inverse;
    }

    // given the factorized block satisfies L * U = P * A * Q
    // return A^-1 = Q * (L * U)^-1 * P
    static Matrix dense_inverse(Matrix const& lu_matrix, BlockPerm const& block_perm) {
        return block_perm.q * inverse_factorized_block(lu_matrix) * block_perm.p;
    }

  private:
    template <Idx rows> using Column = std::array<Scalar, static_cast<std::size_t>(rows)>;

    struct Biggest {
        Idx row;
        Idx col;
        double score;
    };
    // biggest |a|^2 in the bottom right corner from (pivot, pivot), column-major: the first one wins ties, as in Eigen
    // A running maximum per row (fixed size, independent rows), then a reduction over the rows: the first column
    // that has the maximum wins, then the first row.
    static Biggest find_biggest(Matrix const& matrix, Idx pivot) {
        // static: read in the lambda below without a capture (MSVC)
        static constexpr double skip = std::numeric_limits<double>::infinity(); // rows above the pivot: never bigger
        std::array<double, size> row_score; // NOLINT(cppcoreguidelines-pro-type-member-init)
        std::array<Idx, size> row_col;      // NOLINT(cppcoreguidelines-pro-type-member-init)
        unrolled_for<size>([&matrix, &row_score, &row_col, pivot]<Idx r> {
            std::get<r>(row_score) = r >= pivot ? abs2(matrix(r, pivot)) : skip;
            std::get<r>(row_col) = pivot;
        });
        for (Idx const c : IdxRange{pivot + 1, size}) {
            unrolled_for<size>([&matrix, &row_score, &row_col, c]<Idx r> {
                double const score = abs2(matrix(r, c));
                bool const is_bigger = score > std::get<r>(row_score);
                std::get<r>(row_score) = is_bigger ? score : std::get<r>(row_score);
                std::get<r>(row_col) = is_bigger ? c : std::get<r>(row_col);
            });
        }
        Biggest biggest{.row = pivot, .col = row_col[pivot], .score = row_score[pivot]};
        for (Idx const r : IdxRange{pivot + 1, size}) {
            bool const is_bigger =
                row_score[r] > biggest.score || (row_score[r] == biggest.score && row_col[r] < biggest.col);
            biggest = is_bigger ? Biggest{.row = r, .col = row_col[r], .score = row_score[r]} : biggest;
        }
        return biggest;
    }
};

} // namespace power_grid_model::math_solver
