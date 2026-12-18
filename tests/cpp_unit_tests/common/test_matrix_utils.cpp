// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include <power_grid_model/common/matrix_utils.hpp>

#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/three_phase_tensor.hpp>

#include <doctest/doctest.h>

#include <complex>

namespace power_grid_model {

TEST_CASE("Test matrix utils") {
    using namespace std::complex_literals;
    SUBCASE("General asymmetric matrix with distinct entries") {
        ComplexTensor<asymmetric_t> matrix;
        matrix << (1.0 + 10.0i), (2.0 + 20.0i), (4.0 + 40.0i), //
            (8.0 + 80.0i), (16.0 + 160.0i), (32.0 + 320.0i),   //
            (64.0 + 640.0i), (128.0 + 1280.0i), (256.0 + 2560.0i);

        DoubleComplex const expected_diag = ((1.0 + 10.0i) + (16.0 + 160.0i) + (256.0 + 2560.0i)) / 3.0;
        DoubleComplex const expected_off_diag =
            ((2.0 + 20.0i) + (4.0 + 40.0i) + (8.0 + 80.0i) + (32.0 + 320.0i) + (64.0 + 640.0i) + (128.0 + 1280.0i)) /
            6.0;

        CHECK(cabs(average_of_diagonal_of_matrix(matrix) - expected_diag) < numerical_tolerance);
        CHECK(cabs(average_of_off_diagonal_of_matrix(matrix) - expected_off_diag) < numerical_tolerance);
    }

    SUBCASE("Symmetric matrix with distinct off-diagonal entries") {
        ComplexTensor<asymmetric_t> const matrix{1.0 + 2.0i, 3.0 + 4.0i,  5.0 + 6.0i,
                                                 7.0 + 8.0i, 9.0 + 10.0i, 11.0 + 12.0i};

        DoubleComplex const expected_diag = ((1.0 + 2.0i) + (3.0 + 4.0i) + (5.0 + 6.0i)) / 3.0;
        DoubleComplex const expected_off_diag = ((7.0 + 8.0i) + (9.0 + 10.0i) + (11.0 + 12.0i)) / 3.0;

        CHECK(cabs(average_of_diagonal_of_matrix(matrix) - expected_diag) < numerical_tolerance);
        CHECK(cabs(average_of_off_diagonal_of_matrix(matrix) - expected_off_diag) < numerical_tolerance);
    }
}

} // namespace power_grid_model
