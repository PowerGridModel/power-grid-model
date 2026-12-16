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

// Permutation matrix of a fixed size: P(i, indices[i]) = 1, so that (P * A)(i, :) = A(indices[i], :).
// The inverse indices are stored as well, so that A * P is a gather too: (A * P)(:, j) = A(:, inverse[j]).
template <int size> class Permutation {
  public:
    using Index = int8_t;
    static_assert(size > 0 && std::in_range<Index>(size));
    using Indices = std::array<Index, size>;

    constexpr Permutation() : Permutation{identity_indices()} {}

    // The permutation that applies the row swaps (i, swaps[i]) to the rows of a matrix, in order of i.
    static constexpr Permutation from_row_swaps(Indices const& swaps) {
        Indices indices = identity_indices();
        for (Idx const i : IdxRange{size}) {
            std::swap(indices[i], indices[swaps[i]]);
        }
        return Permutation{indices};
    }
    // The permutation that applies the column swaps (j, swaps[j]) to the columns of a matrix, in order of j.
    static constexpr Permutation from_column_swaps(Indices const& swaps) { return from_row_swaps(swaps).transpose(); }

    constexpr Permutation transpose() const { return Permutation{inverse_, indices_}; }
    constexpr Indices const& indices() const { return indices_; }

    // P * A
    template <three_phase_tensor::custom_array A>
        requires(A::RowsAtCompileTime == size)
    friend constexpr auto operator*(Permutation const& p, A const& a) {
        return three_phase_tensor::Array<typename A::Scalar, size, A::ColsAtCompileTime>{
            three_phase_tensor::generate_tag, [&p, &a](Idx r, Idx c) { return a(p.indices_[r], c); }};
    }
    // A * P
    template <three_phase_tensor::custom_array A>
        requires(A::ColsAtCompileTime == size)
    friend constexpr auto operator*(A const& a, Permutation const& p) {
        return three_phase_tensor::Array<typename A::Scalar, A::RowsAtCompileTime, size>{
            three_phase_tensor::generate_tag, [&p, &a](Idx r, Idx c) { return a(r, p.inverse_[c]); }};
    }

  private:
    constexpr explicit Permutation(Indices const& indices) : indices_{indices} {
        for (Idx const i : IdxRange{size}) {
            inverse_[indices_[i]] = static_cast<Index>(i);
        }
    }
    constexpr Permutation(Indices const& indices, Indices const& inverse) : indices_{indices}, inverse_{inverse} {}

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
                    row_swaps[remaining] = static_cast<int8_t>(remaining);
                    col_swaps[remaining] = static_cast<int8_t>(remaining);
                }
                break;
            }

            // perturb pivot if needed
            double abs_pivot = std::sqrt(biggest_score);
            perturb_pivot_if_needed(perturb_threshold, matrix(row_biggest, col_biggest), abs_pivot,
                                    has_pivot_perturbation);
            max_pivot = std::max(max_pivot, abs_pivot);

            // swap rows and columns
            row_swaps[pivot] = static_cast<int8_t>(row_biggest);
            col_swaps[pivot] = static_cast<int8_t>(col_biggest);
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
            for (Idx const c : IdxRange{pivot + 1, size}) {
                Scalar const u = matrix(pivot, c);
                for (Idx const r : IdxRange{pivot + 1, size}) {
                    matrix(r, c) -= three_phase_tensor::multiply(matrix(r, pivot), u);
                }
            }
        }

        block_perm.p = PermutationType::from_row_swaps(row_swaps);
        block_perm.q = PermutationType::from_column_swaps(col_swaps);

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
                if constexpr (factor == TriangularFactor::lower) {
                    for (Idx const k : IdxRange{size}) {
                        Scalar const x = rhs(k, c);
                        for (Idx const r : IdxRange{k + 1, size}) {
                            rhs(r, c) -= three_phase_tensor::multiply(lu_matrix(r, k), x);
                        }
                    }
                } else {
                    for (Idx const step : IdxRange{size}) {
                        Idx const k = size - 1 - step;
                        Scalar const x = three_phase_tensor::divide(rhs(k, c), lu_matrix(k, k));
                        rhs(k, c) = x;
                        for (Idx const r : IdxRange{k}) {
                            rhs(r, c) -= three_phase_tensor::multiply(lu_matrix(r, k), x);
                        }
                    }
                }
            }
        } else {
            static_assert(R::ColsAtCompileTime == size);
            static constexpr bool forward = factor == TriangularFactor::upper;
            for (Idx const step : IdxRange{size}) {
                Idx const c = forward ? step : size - 1 - step;
                for (Idx const previous_step : IdxRange{step}) {
                    Idx const k = forward ? previous_step : size - 1 - previous_step;
                    Scalar const factor_value = lu_matrix(k, c);
                    for (Idx const r : IdxRange{R::RowsAtCompileTime}) {
                        rhs(r, c) -= three_phase_tensor::multiply(rhs(r, k), factor_value);
                    }
                }
                if constexpr (factor == TriangularFactor::upper) {
                    // multiply by the reciprocal: no division (and its range check) per coefficient
                    Scalar const inverse_diagonal = three_phase_tensor::divide(Scalar{1.0}, lu_matrix(c, c));
                    for (Idx const r : IdxRange{R::RowsAtCompileTime}) {
                        rhs(r, c) = three_phase_tensor::multiply(rhs(r, c), inverse_diagonal);
                    }
                }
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
    struct Biggest {
        Idx row;
        Idx col;
        double score;
    };
    // biggest |a|^2 in the bottom right corner from (pivot, pivot), column-major: the first one wins ties, as in Eigen
    static Biggest find_biggest(Matrix const& matrix, Idx pivot) {
        Biggest biggest{.row = pivot, .col = pivot, .score = abs2(matrix(pivot, pivot))};
        for (Idx const c : IdxRange{pivot, size}) {
            for (Idx const r : IdxRange{pivot, size}) {
                double const score = abs2(matrix(r, c));
                bool const is_bigger = score > biggest.score;
                biggest.row = is_bigger ? r : biggest.row;
                biggest.col = is_bigger ? c : biggest.col;
                biggest.score = is_bigger ? score : biggest.score;
            }
        }
        return biggest;
    }
};

} // namespace power_grid_model::math_solver
