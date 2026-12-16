// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include <power_grid_model/math_solver/dense_lu_factor.hpp>

#include <power_grid_model/common/eigen_adapters.hpp>        // cross-check, removed with Eigen
#include <power_grid_model/math_solver/sparse_lu_solver.hpp> // EigenDenseLUFactor, removed with Eigen

#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/counting_iterator.hpp>
#include <power_grid_model/common/exception.hpp>
#include <power_grid_model/common/three_phase_tensor.hpp>

#include <doctest/doctest.h>

#include <Eigen/Core>

#include <array>
#include <concepts>
#include <random>

namespace power_grid_model::math_solver {
namespace {
using three_phase_tensor::Array;
using three_phase_tensor::generate_tag;

template <class T, int rows, int cols>
double max_difference(Array<T, rows, cols> const& x, Array<T, rows, cols> const& y) {
    double result{};
    for (Idx const i : IdxRange{x.size()}) {
        result = std::max(result, cabs(x(i) - y(i)));
    }
    return result;
}

template <class T, int n> Array<T, n, n> random_matrix(std::mt19937_64& generator) {
    std::uniform_real_distribution<double> distribution{-1.0, 1.0};
    return Array<T, n, n>{generate_tag, [&](Idx /* r */, Idx /* c */) {
                              if constexpr (std::same_as<T, DoubleComplex>) {
                                  double const real = distribution(generator);
                                  return T{real, distribution(generator)};
                              } else {
                                  return distribution(generator);
                              }
                          }};
}

template <class T, int n> void check_factorization(Array<T, n, n> const& matrix) {
    using LUFactor = DenseLUFactor<Array<T, n, n>>;
    auto lu_matrix = matrix;
    typename LUFactor::BlockPerm block_perm{};
    bool has_pivot_perturbation{false};
    LUFactor::factorize_block_in_place(lu_matrix, block_perm, 0.0, false, has_pivot_perturbation);
    CHECK_FALSE(has_pivot_perturbation);

    // L * U = P * A * Q
    Array<T, n, n> const lower{generate_tag, [&lu_matrix](Idx r, Idx c) {
                                   if (r == c) {
                                       return T{1.0};
                                   }
                                   return r > c ? lu_matrix(r, c) : T{};
                               }};
    Array<T, n, n> const upper{generate_tag, [&lu_matrix](Idx r, Idx c) { return r <= c ? lu_matrix(r, c) : T{}; }};
    Array<T, n, n> const permuted = block_perm.p * matrix * block_perm.q;
    CHECK(max_difference(Array<T, n, n>{dot(lower, upper)}, permuted) < 1e-12);

    // full pivoting: |L| <= 1 and |U| <= |U diagonal| per row
    for (Idx const c : IdxRange{n}) {
        for (Idx const r : IdxRange{c + 1, n}) {
            CHECK(cabs(lu_matrix(r, c)) <= 1.0);
            CHECK(cabs(lu_matrix(c, r)) <= cabs(lu_matrix(c, c)));
        }
    }

    // inverse
    auto const inverse = LUFactor::dense_inverse(lu_matrix, block_perm);
    CHECK(max_difference(Array<T, n, n>{dot(matrix, inverse)}, Array<T, n, n>::Identity()) < 1e-10);

    // left and right solves
    auto const rhs = Array<T, n, 2>{generate_tag, [](Idx r, Idx c) { return T{static_cast<double>(r - c)}; }};
    auto x = block_perm.p * rhs;
    LUFactor::template triangular_solve_inplace<TriangularSolveSide::left, TriangularFactor::lower>(lu_matrix, x);
    LUFactor::template triangular_solve_inplace<TriangularSolveSide::left, TriangularFactor::upper>(lu_matrix, x);
    x = block_perm.q * x;
    CHECK(max_difference(Array<T, n, 2>{dot(matrix, x)}, rhs) < 1e-10);

    auto const lhs = Array<T, 2, n>{generate_tag, [](Idx r, Idx c) { return T{static_cast<double>(r + c)}; }};
    auto y = lhs * block_perm.q;
    LUFactor::template triangular_solve_inplace<TriangularSolveSide::right, TriangularFactor::upper>(lu_matrix, y);
    LUFactor::template triangular_solve_inplace<TriangularSolveSide::right, TriangularFactor::lower>(lu_matrix, y);
    y = y * block_perm.p; // y * P
    CHECK(max_difference(Array<T, 2, n>{dot(y, matrix)}, lhs) < 1e-10);
}

template <class T, int n> void check_random_factorizations() {
    std::mt19937_64 generator{n}; // NOLINT(bugprone-random-generator-seed,cert-msc32-c,cert-msc51-cpp): reproducible
    for (Idx const i : IdxRange{20}) {
        CAPTURE(i);
        check_factorization<T, n>(random_matrix<T, n>(generator));
    }
}

template <class T, int n> void check_singular() {
    using LUFactor = DenseLUFactor<Array<T, n, n>>;
    std::mt19937_64 generator{n + 100}; // NOLINT(bugprone-random-generator-seed,cert-msc32-c,cert-msc51-cpp)
    auto rank_deficient = random_matrix<T, n>(generator);
    rank_deficient.row(n - 1) = T{}; // exactly singular
    Array<T, n, n> const zero{};

    for (auto const& matrix : {rank_deficient, zero}) {
        typename LUFactor::BlockPerm block_perm{};
        bool has_pivot_perturbation{false};
        auto lu_matrix = matrix;
        CHECK_THROWS_AS(LUFactor::factorize_block_in_place(lu_matrix, block_perm, 0.0, false, has_pivot_perturbation),
                        SparseMatrixError);

        // perturbation makes it solvable
        lu_matrix = matrix;
        has_pivot_perturbation = false;
        double const threshold = 1e-13;
        LUFactor::factorize_block_in_place(lu_matrix, block_perm, threshold, true, has_pivot_perturbation);
        CHECK(has_pivot_perturbation);
        for (Idx const i : IdxRange{n}) {
            CHECK(cabs(lu_matrix(i, i)) >= threshold * (1.0 - 1e-15));
        }
    }
}
} // namespace

TEST_CASE("Permutation") {
    // swaps (0, 2), (1, 1), (2, 2): rows 0 and 2 swapped
    auto const p = Permutation<3>::from_row_swaps({2, 1, 2});
    auto const q = Permutation<3>::from_column_swaps({1, 2, 2});
    Array<double, 3, 3> const matrix{generate_tag, [](Idx r, Idx c) { return static_cast<double>((10 * r) + c); }};

    auto const permuted_rows = p * matrix;
    CHECK(permuted_rows(0, 1) == matrix(2, 1));
    CHECK(permuted_rows(1, 1) == matrix(1, 1));
    CHECK(permuted_rows(2, 1) == matrix(0, 1));

    // columns: swap (0, 1) gives [1, 0, 2], then swap (1, 2) gives [1, 2, 0]
    auto const permuted_cols = matrix * q;
    CHECK(permuted_cols(1, 0) == matrix(1, 1));
    CHECK(permuted_cols(1, 1) == matrix(1, 2));
    CHECK(permuted_cols(1, 2) == matrix(1, 0));

    // P^T undoes P
    CHECK((p.transpose() * permuted_rows == matrix).all());
    CHECK((permuted_cols * q.transpose() == matrix).all());
    Array<double, 3, 1> const vector{1.0, 2.0, 3.0};
    CHECK((p * vector)(0) == 3.0);
}

TEST_CASE("Dense LU factor") {
    using Matrix3 = Array<double, 3, 3>;
    using LUFactor = DenseLUFactor<Matrix3>;
    auto const make = [](std::array<double, 9> const& row_major) {
        return Matrix3{generate_tag, [&row_major](Idx r, Idx c) { return row_major[(r * 3) + c]; }};
    };

    Matrix3 const lu_matrix = make({11.0, 12.0, 13.0, 2.0, 22.0, 23.0, 3.0, 4.0, 33.0});
    Matrix3 const unit_lower = make({1.0, 0.0, 0.0, 2.0, 1.0, 0.0, 3.0, 4.0, 1.0});
    Matrix3 const upper = make({11.0, 12.0, 13.0, 0.0, 22.0, 23.0, 0.0, 0.0, 33.0});
    Matrix3 const original_rhs = make({1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0});

    SUBCASE("Left solve with unit lower factor") {
        Matrix3 rhs = original_rhs;
        LUFactor::triangular_solve_inplace<TriangularSolveSide::left, TriangularFactor::lower>(lu_matrix, rhs);
        CHECK(max_difference(Matrix3{dot(unit_lower, rhs)}, original_rhs) < 1e-12);
    }
    SUBCASE("Left solve with upper factor") {
        Matrix3 rhs = original_rhs;
        LUFactor::triangular_solve_inplace<TriangularSolveSide::left, TriangularFactor::upper>(lu_matrix, rhs);
        CHECK(max_difference(Matrix3{dot(upper, rhs)}, original_rhs) < 1e-12);
    }
    SUBCASE("Right solve with unit lower factor") {
        Matrix3 rhs = original_rhs;
        LUFactor::triangular_solve_inplace<TriangularSolveSide::right, TriangularFactor::lower>(lu_matrix, rhs);
        CHECK(max_difference(Matrix3{dot(rhs, unit_lower)}, original_rhs) < 1e-12);
    }
    SUBCASE("Right solve with upper factor") {
        Matrix3 rhs = original_rhs;
        LUFactor::triangular_solve_inplace<TriangularSolveSide::right, TriangularFactor::upper>(lu_matrix, rhs);
        CHECK(max_difference(Matrix3{dot(rhs, upper)}, original_rhs) < 1e-12);
    }
    SUBCASE("Solve a column view") {
        Matrix3 rhs = original_rhs;
        LUFactor::triangular_solve_inplace<TriangularSolveSide::left, TriangularFactor::upper>(lu_matrix, rhs.col(1));
        Matrix3 expected = original_rhs;
        LUFactor::triangular_solve_inplace<TriangularSolveSide::left, TriangularFactor::upper>(lu_matrix, expected);
        CHECK(rhs(0, 1) == expected(0, 1));
        CHECK(rhs(2, 1) == expected(2, 1));
        CHECK(rhs(0, 0) == original_rhs(0, 0));
    }
    SUBCASE("Dense inverse") {
        // [4 1 5; 3 7 0; 2 0 6]: cofactor matrix divided by determinant
        Matrix3 const matrix = make({4.0, 1.0, 5.0, 3.0, 7.0, 0.0, 2.0, 0.0, 6.0});
        Matrix3 const expected_inverse = make({42.0, -6.0, -35.0, -18.0, 14.0, 15.0, -14.0, 2.0, 25.0}) / 80.0;

        Matrix3 factorized_matrix = matrix;
        LUFactor::BlockPerm block_perm{};
        bool has_pivot_perturbation = false;
        LUFactor::factorize_block_in_place(factorized_matrix, block_perm, epsilon, false, has_pivot_perturbation);
        Matrix3 const inverse = LUFactor::dense_inverse(factorized_matrix, block_perm);

        CHECK_FALSE(has_pivot_perturbation);
        // the biggest coefficient (7 at (1, 1)) is the first pivot
        CHECK(factorized_matrix(0, 0) == 7.0);
        CHECK(max_difference(inverse, expected_inverse) < 1e-12);
        CHECK(max_difference(Matrix3{dot(matrix, inverse)}, Matrix3::Identity()) < 1e-12);
    }
    SUBCASE("Ties: the first biggest coefficient in column-major order is the pivot") {
        Matrix3 matrix = make({1.0, 2.0, 0.0, -2.0, 1.0, 0.0, 0.0, 0.0, 1.0});
        LUFactor::BlockPerm block_perm{};
        bool has_pivot_perturbation = false;
        LUFactor::factorize_block_in_place(matrix, block_perm, 0.0, false, has_pivot_perturbation);
        CHECK(block_perm.p.indices() == Permutation<3>::Indices{1, 0, 2}); // (1, 0) comes before (0, 1)
        CHECK(matrix(0, 0) == -2.0);
    }
}

TEST_CASE_TEMPLATE("Dense LU factor - random blocks", T, double, DoubleComplex) {
    check_random_factorizations<T, 2>();
    check_random_factorizations<T, 3>();
    check_random_factorizations<T, 4>();
    check_random_factorizations<T, 6>();
    check_random_factorizations<T, 12>();
}

TEST_CASE_TEMPLATE("Dense LU factor - singular blocks", T, double, DoubleComplex) {
    check_singular<T, 2>();
    check_singular<T, 6>();
    check_singular<T, 12>();
}

TEST_CASE("Dense LU factor - ill-conditioned block") {
    using Matrix2 = Array<double, 2, 2>;
    using LUFactor = DenseLUFactor<Matrix2>;
    // pivots 1 and 1e-17: below machine precision relative to the biggest pivot
    Matrix2 const matrix{Array<double, 2, 1>{generate_tag, [](Idx r, Idx /* c */) { return r == 0 ? 1.0 : 1e-17; }}};
    LUFactor::BlockPerm block_perm{};
    bool has_pivot_perturbation = false;
    auto lu_matrix = matrix;
    CHECK_THROWS_AS(LUFactor::factorize_block_in_place(lu_matrix, block_perm, 0.0, false, has_pivot_perturbation),
                    SparseMatrixError);
    // perturbed to the threshold
    lu_matrix = matrix;
    LUFactor::factorize_block_in_place(lu_matrix, block_perm, 1e-13, true, has_pivot_perturbation);
    CHECK(has_pivot_perturbation);
    CHECK(lu_matrix(1, 1) == 1e-13);
}

// Cross-check against the Eigen-based factorization that this one replaces: same pivots, same perturbation and
// singularity outcome, and the same factors up to rounding.
namespace {
template <class T, int n>
void check_same_as_eigen(Array<T, n, n> const& matrix, double threshold, bool use_perturbation) {
    using NewFactor = DenseLUFactor<Array<T, n, n>>;
    using EigenMatrix = Eigen::Matrix<T, n, n, Eigen::ColMajor>;
    using EigenFactor = EigenDenseLUFactor<EigenMatrix>;

    auto new_lu = matrix;
    typename NewFactor::BlockPerm new_perm{};
    bool new_perturbed{false};
    bool new_throws{false};
    try {
        NewFactor::factorize_block_in_place(new_lu, new_perm, threshold, use_perturbation, new_perturbed);
    } catch (SparseMatrixError const&) {
        new_throws = true;
    }

    EigenMatrix const eigen_original = eigen_matrix(matrix);
    EigenMatrix eigen_lu = eigen_original;
    typename EigenFactor::BlockPerm eigen_perm{};
    bool eigen_perturbed{false};
    bool eigen_throws{false};
    try {
        EigenFactor::factorize_block_in_place(eigen_lu, eigen_perm, threshold, use_perturbation, eigen_perturbed);
    } catch (SparseMatrixError const&) {
        eigen_throws = true;
    }

    REQUIRE(new_throws == eigen_throws);
    CHECK(new_perturbed == eigen_perturbed);
    if (new_throws) {
        return;
    }
    // same pivots: P * A * Q is the same matrix
    EigenMatrix const eigen_permuted = eigen_perm.p * eigen_original * eigen_perm.q;
    Array<T, n, n> const new_permuted = new_perm.p * matrix * new_perm.q;
    for (Idx const c : IdxRange{n}) {
        for (Idx const r : IdxRange{n}) {
            CHECK(new_permuted(r, c) == eigen_permuted(r, c));
            CHECK(cabs(new_lu(r, c) - eigen_lu(r, c)) <= 1e-12 * (1.0 + cabs(eigen_lu(r, c))));
        }
    }
    if (!new_perturbed) {
        EigenMatrix const eigen_inverse = EigenFactor::dense_inverse(eigen_lu, eigen_perm);
        auto const new_inverse = NewFactor::dense_inverse(new_lu, new_perm);
        for (Idx const c : IdxRange{n}) {
            for (Idx const r : IdxRange{n}) {
                CHECK(cabs(new_inverse(r, c) - eigen_inverse(r, c)) <= 1e-10 * (1.0 + cabs(eigen_inverse(r, c))));
            }
        }
    }
}

template <class T, int n> void check_against_eigen() {
    std::mt19937_64 generator{n + 200};
    std::uniform_int_distribution<int> small_integer{-2, 2};
    for (Idx const i : IdxRange{20}) {
        CAPTURE(i);
        auto const matrix = random_matrix<T, n>(generator);
        check_same_as_eigen<T, n>(matrix, 0.0, false);
        check_same_as_eigen<T, n>(matrix, 1e-13, true);
        // a zero row: singular, or perturbed
        auto singular = matrix;
        singular.row(i % n) = T{};
        check_same_as_eigen<T, n>(singular, 0.0, false);
        check_same_as_eigen<T, n>(singular, 1e-13, true);
        // badly scaled row: perturbed with a large threshold
        auto badly_scaled = matrix;
        badly_scaled.row(i % n) *= 1e-15;
        check_same_as_eigen<T, n>(badly_scaled, 1e-13, true);
        if constexpr (std::same_as<T, double>) {
            // many ties: the same pivot order, as long as the arithmetic is exact
            Array<T, n, n> const ties{generate_tag,
                                      [&](Idx /* r */, Idx /* c */) { return double(small_integer(generator)); }};
            check_same_as_eigen<T, n>(ties, 0.0, false);
            check_same_as_eigen<T, n>(ties, 1e-13, true);
        }
    }
    check_same_as_eigen<T, n>(Array<T, n, n>{}, 0.0, false);
    check_same_as_eigen<T, n>(Array<T, n, n>{}, 1e-13, true);
}
} // namespace

TEST_CASE_TEMPLATE("Dense LU factor - same as the Eigen-based factorization", T, double, DoubleComplex) {
    check_against_eigen<T, 2>();
    check_against_eigen<T, 3>();
    check_against_eigen<T, 4>();
    check_against_eigen<T, 6>();
    check_against_eigen<T, 12>();
}

} // namespace power_grid_model::math_solver
