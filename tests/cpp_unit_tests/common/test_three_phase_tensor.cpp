// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include <power_grid_model/common/three_phase_tensor.hpp>

#include <power_grid_model/auxiliary/output.hpp>
#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/counting_iterator.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <concepts>
#include <functional>
#include <limits>
#include <type_traits>

namespace power_grid_model {

using namespace std::complex_literals;

namespace {
constexpr bool close(auto const& x, auto const& y) { return abs2(x - y) < 1e-20; }

constexpr bool real_tensor_case(double scale) {
    RealValue<asymmetric_t> const x{scale, 2.0 * scale, 3.0 * scale};
    RealValue<asymmetric_t> const repeated{scale};
    RealTensor<asymmetric_t> m;
    m << 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0;
    auto const product = dot(m, x);
    auto const outer = vector_outer_product(x, repeated);
    auto const diagonal = dot(as_diag(x), m, as_diag(repeated));
    auto const scaled = diag_mult(x, m, repeated);
    auto copy = m;
    copy = hermitian_transpose(copy);
    copy.col(0) += copy.col(1);
    add_diag(copy, -x);
    std::array const checks{
        // construction and storage order
        (RealValue<asymmetric_t>{} == 0.0).all(),
        (repeated == scale).all(),
        RealTensor<asymmetric_t>{x}(1, 1) == 2.0 * scale,
        m.data()[1] == 4.0,
        m.data()[3] == 2.0,
        // products
        (product == RealValue<asymmetric_t>{14.0 * scale, 32.0 * scale, 50.0 * scale}).all(),
        outer(2, 1) == 3.0 * scale * scale,
        (diagonal == scaled).all(),
        (x * repeated / scale == x).all(),
        // transpose, column view and add_diag
        copy(0, 0) == 5.0 - scale,
        copy(2, 0) == 9.0,
        copy(1, 1) == 5.0 - 2.0 * scale,
        // reductions
        sum_val(x) == 6.0 * scale,
        mean_val(x) == 2.0 * scale,
        max_val(x) == 3.0 * scale,
        (sum_row(m) == RealValue<asymmetric_t>{6.0, 15.0, 24.0}).all(),
        any_zero(RealValue<asymmetric_t>{0.0, scale, scale}),
        !all_zero(x),
    };
    return std::ranges::all_of(checks, std::identity{});
}

constexpr bool complex_tensor_case(double scale) {
    ComplexValue<asymmetric_t> const rotated{DoubleComplex{scale, 0.0}};
    auto const repeated = piecewise_complex_value<asymmetric_t>(DoubleComplex{scale, scale});
    ComplexValue<asymmetric_t> const combined{real(repeated), imag(repeated)};
    ComplexTensor<asymmetric_t> m;
    m << 4.0 + 1.0i, 1.0 - 2.0i, 2.0, 0.5i, 5.0 - 1.0i, 0.5, 1.0, 0.25i, 6.0 + 2.0i;
    auto const identity = dot(m, inv(m));
    auto const adjoint = hermitian_transpose(m);
    auto const sequences = dot(get_sym_matrix_inv(), rotated);
    std::array const checks{
        // inverse and hermitian transpose
        std::ranges::all_of(IdxRange{9},
                            [&](Idx i) { return close(identity(i), DoubleComplex{i % 4 == 0 ? 1.0 : 0.0}); }),
        std::ranges::all_of(IdxRange{9}, [&](Idx i) { return adjoint(i % 3, i / 3) == conj(m(i / 3, i % 3)); }),
        // symmetric phasor and sequence components
        close(rotated(1), scale * a2),
        close(rotated(2), scale * a),
        close(sequences(0), DoubleComplex{}),
        close(sequences(1), DoubleComplex{scale}),
        close(sequences(2), DoubleComplex{}),
        close(pos_seq(rotated), DoubleComplex{scale}),
        // real and imaginary parts
        (combined == repeated).all(),
        (real(repeated) == scale).all(),
        // real-valued abs2 and conj
        (abs2(RealValue<asymmetric_t>{scale}) == scale * scale).all(),
        (conj(RealValue<asymmetric_t>{scale}) == scale).all(),
    };
    return std::ranges::all_of(checks, std::identity{});
}

constexpr bool tensor4_case(double scale) {
    ComplexTensor4 const m{scale,       2.0 * scale, 3.0 * scale, 4.0 * scale, 5.0 * scale,
                           6.0 * scale, 7.0 * scale, 8.0 * scale, 9.0 * scale, 10.0 * scale};
    auto const product = dot(m, ComplexTensor4{DoubleComplex{2.0}});
    auto const adjoint = hermitian_transpose(m);
    std::array const checks{
        (product == 2.0 * m).all(), (adjoint == m).all(),       m(0, 3) == 7.0 * scale,
        m(2, 3) == 10.0 * scale,    m.data()[4] == 5.0 * scale, (ComplexTensor4{} == 0.0).all(),
    };
    return std::ranges::all_of(checks, std::identity{});
}

constexpr bool sqrt_tensor_case(double scale) {
    auto const roots = sqrt(RealValue<asymmetric_t>{scale * scale});
    return (roots == scale).all();
}

constexpr bool real_math_tensor_case(double scale) {
    RealValue<asymmetric_t> const angles{0.0, scale, -scale};
    auto const cosines = cos(angles);
    auto const sines = sin(angles);
    return (cabs(cosines * cosines + sines * sines - 1.0) < 1e-12).all();
}

constexpr bool complex_math_tensor_case(double scale) {
    RealValue<asymmetric_t> const angles{0.0, scale, -scale};
    auto const phasors = exp(1.0i * angles);
    auto const magnitudes = cabs(phasors);
    auto const cosines = cos(angles);
    auto const sines = sin(angles);
    return std::ranges::all_of(IdxRange{3}, [&](Idx i) {
        return close(magnitudes(i), 1.0) && close(real(phasors)(i), cosines(i)) && close(imag(phasors)(i), sines(i)) &&
               close(arg(phasors)(i), angles(i));
    });
}

constexpr bool nan_tensor_case(double scale) {
    RealValue<asymmetric_t> x{scale, nan, nan};
    update_real_value<asymmetric_t>(RealValue<asymmetric_t>{nan, 2.0, nan}, x, scale);
    return !is_nan(x) && is_nan(RealValue<asymmetric_t>{nan}) && x(0) == scale && x(1) == 2.0 * scale && is_nan(x(2)) &&
           imag(piecewise_complex_value(DoubleComplex{scale, nan})).isNaN().all();
}

template <auto Test> constexpr void check_constexpr_if_supported() {
    if constexpr (requires { typename std::bool_constant<Test(1.0)>; }) {
        static_assert(Test(1.0));
    }
}

// complex_tensor_case and tensor4_case: runtime only. Clang cannot constant-evaluate libstdc++ std::complex compound
// assignment (until P1383, C++26).
static_assert(real_tensor_case(1.0) && real_tensor_case(2.0));
static_assert([] {
    check_constexpr_if_supported<sqrt_tensor_case>();
    check_constexpr_if_supported<real_math_tensor_case>();
    check_constexpr_if_supported<complex_math_tensor_case>();
    check_constexpr_if_supported<nan_tensor_case>();
    return true;
}());
} // namespace

TEST_CASE("Three phase tensor constexpr and runtime") {
    auto const scale = GENERATE(1.0, 2.0);
    CHECK(real_tensor_case(scale));
    CHECK(complex_tensor_case(scale));
    CHECK(tensor4_case(scale));
    CHECK(sqrt_tensor_case(scale));
    CHECK(real_math_tensor_case(scale));
    CHECK(complex_math_tensor_case(scale));
    CHECK(nan_tensor_case(scale));
}

TEST_CASE("Three phase tensor") {
    SUBCASE("Negative-zero reductions") {
        RealValue<asymmetric_t> const vector{-0.0, -0.0, -0.0};
        RealTensor<asymmetric_t> matrix;
        matrix << -0.0, -0.0, -0.0, -0.0, -0.0, -0.0, -0.0, -0.0, -0.0;
        CHECK(std::signbit(sum_val(vector)));
        CHECK(std::signbit(mean_val(vector)));
        auto const rows = sum_row(matrix);
        for (Idx const r : IdxRange{3}) {
            CHECK(std::signbit(rows(r)));
        }
    }

    SUBCASE("Test vectors") {
        RealValue<asymmetric_t> vec1;
        vec1 << 1, 2, 3;
        RealValue<asymmetric_t> vec2;
        vec2 << 4, 5, 6;
        RealValue<asymmetric_t> vec3 = vec1 * vec2;
        CHECK(vec3(0) == 4);
        RealValue<asymmetric_t> vec4 = cos(vec1);
        CHECK(vec4(0) == doctest::Approx(cos(1)));
        RealValue<asymmetric_t> vec5 = vec1 / vec2;
        CHECK(vec5(1) == doctest::Approx(0.4));
        ComplexValue<asymmetric_t> vec6 = vec1 * exp(1.0i * vec2);
        CHECK(cabs(vec6(1) - DoubleComplex(2.0 * cos(5.0), 2.0 * sin(5.0))) < 1e-8);
        CHECK(max_val(vec1) == 3.0);
        CHECK(max_val(3.0) == 3.0);
        ComplexValue<asymmetric_t> vec7;
        vec7 << 1.0, 2.0, 3.0;
        CHECK(real(sum_val(vec7)) == 6.0);
        CHECK(real(mean_val(vec7)) == 2.0);
        CHECK(real(sum_val(DoubleComplex{1.0, 0.0})) == 1.0);
        CHECK(real(mean_val(DoubleComplex{1.0, 0.0})) == 1.0);
    }

    SUBCASE("Test vector initialization with single value") {
        RealValue<asymmetric_t> vec6{5.0};
        CHECK(vec6(0) == doctest::Approx(5.0));
        CHECK(vec6(1) == doctest::Approx(5.0));
        CHECK(vec6(2) == doctest::Approx(5.0));
        ComplexValue<asymmetric_t> vec7{1.0};
        CHECK(cabs(vec7(0) - 1.0) < 1e-8);
        CHECK(cabs(vec7(1) - a2) < 1e-8);
        CHECK(cabs(vec7(2) - a) < 1e-8);
        static_assert(RealValue<symmetric_t>{1.0} == 1.0);
        static_assert(ComplexValue<symmetric_t>{1.0} == 1.0);
        CHECK(real(vec7)(0) == 1.0);
    }

    SUBCASE("Test complex vector piecewise initialization with single value") {
        ComplexValue<asymmetric_t> vec7 = piecewise_complex_value<asymmetric_t>(1.0);
        CHECK(cabs(vec7(0) - 1.0) < 1e-8);
        CHECK(cabs(vec7(1) - 1.0) < 1e-8);
        CHECK(cabs(vec7(2) - 1.0) < 1e-8);
    }

    SUBCASE("Test tensors") {
        RealValue<asymmetric_t> vec1;
        vec1 << 1, 2, 3;
        RealValue<asymmetric_t> vec2;
        vec2 << 4, 5, 6;
        RealTensor<asymmetric_t> mat = vector_outer_product(vec1, vec2);
        CHECK(mat(0, 0) == 4.0);
        CHECK(mat(2, 0) == 12.0);
        CHECK(mat(0, 2) == 6.0);
        CHECK(vector_outer_product(2.0, 3.0) == 6.0);
        RealTensor<asymmetric_t> mat1;
        mat1 << 1, 2, 3, 4, 5, 6, 7, 8, 9;
        RealValue<asymmetric_t> vec3 = dot(mat1, vec1 + vec2);
        CHECK(vec3(0) == 46.0);
        CHECK(vec3(1) == 109.0);
        CHECK(vec3(2) == 172.0);
        CHECK(dot(2.0, 3.0) == 6.0);
        CHECK(dot(2.0i, 3.0i) == -6.0);
        RealValue<asymmetric_t> vec4 = sum_row(mat1);
        CHECK(vec4(0) == 6.0);
        CHECK(vec4(1) == 15.0);
        CHECK(vec4(2) == 24.0);
        CHECK(sum_row(2.0) == 2.0);
        RealTensor<asymmetric_t> mat3;
        mat3 << 1, 1, 1, 1, 1, 1, 1, 1, 1;
        RealTensor<asymmetric_t> const mat4 = diag_mult(vec1, mat3, vec2);
        CHECK((mat4 == mat).all());
        CHECK(diag_mult(1.0, 2.0, 3.0) == 6.0);
        // test layout
        auto const* arr = reinterpret_cast<double const*>(&mat1);
        CHECK(arr[0] == 1);
        CHECK(arr[2] == 7);
        CHECK(arr[6] == 3);
    }

    SUBCASE("Test tensor initialization and inverse") {
        ComplexTensor<asymmetric_t> const mat{1.0 + 1.0i};
        ComplexTensor<asymmetric_t> mat2;
        mat2 << (1.0 + 1.0i), 0.0, 0.0, 0.0, (1.0 + 1.0i), 0.0, 0.0, 0.0, (1.0 + 1.0i);
        CHECK((mat == mat2).all());
        static_assert(ComplexTensor<symmetric_t>{DoubleComplex{1.0, 1.0}} == DoubleComplex{1.0, 1.0});
        ComplexTensor<asymmetric_t> mat3 = inv(mat2);
        CHECK(cabs(mat3(0, 0) - 1.0 / (1.0 + 1.0i)) < 1e-8);
        CHECK(cabs(inv((1.0 + 1.0i)) - 1.0 / (1.0 + 1.0i)) < 1e-8);
    }

    SUBCASE("Test value initialization") {
        constexpr NodeOutput<symmetric_t> sym{};
        static_assert(sym.id == na_IntID);
        static_assert(sym.energized == na_IntS);
        static_assert(is_nan(sym.id));
        static_assert(is_nan(sym.energized));
        CHECK(is_nan(sym.u_pu));
        CHECK(is_nan(sym.u));
        CHECK(is_nan(sym.u_angle));
        NodeOutput<asymmetric_t> const asym{};
        CHECK(asym.id == na_IntID);
        CHECK(asym.energized == na_IntS);
        CHECK(is_nan(asym.id));
        CHECK(is_nan(asym.energized));
        CHECK(is_nan(asym.u_pu(0)));
        CHECK(is_nan(asym.u(1)));
        CHECK(is_nan(asym.u_angle(2)));
    }

    SUBCASE("Test symmetrical matrix") {
        ComplexTensor<asymmetric_t> const sym = get_sym_matrix();
        ComplexTensor<asymmetric_t> const sym1 = get_sym_matrix_inv();
        ComplexValue<asymmetric_t> const uabc{1.0};
        ComplexValue<asymmetric_t> u012 = dot(sym1, uabc);
        CHECK(cabs(u012(0)) < numerical_tolerance);
        CHECK(cabs(u012(1)) == doctest::Approx(1.0));
        CHECK(cabs(u012(2)) < numerical_tolerance);
        ComplexValue<asymmetric_t> const uabc1 = dot(sym, u012);
        CHECK((cabs(uabc1 - uabc) < numerical_tolerance).all());
    }

    SUBCASE("Test diagonal add") {
        RealTensor<asymmetric_t> mat1;
        mat1 << 1, 2, 3, 4, 5, 6, 7, 8, 9;
        RealValue<asymmetric_t> vec1;
        vec1 << 1, 2, 3;
        RealValue<asymmetric_t> vec2;
        vec2 << 4, 5, 6;
        add_diag(mat1, -vec1 * vec2);
        RealTensor<asymmetric_t> mat2;
        mat2 << -3, 2, 3, 4, -5, 6, 7, 8, -9;
        CHECK((mat1 == mat2).all());
        static_assert([] {
            double x = 5;
            double const y = 10;
            add_diag(x, -y);
            return x;
        }() == -5);
    }

    SUBCASE("Test Hermitian transpose") {
        constexpr double x = 1.0;
        constexpr DoubleComplex y{1.0, 5.0};
        RealTensor<asymmetric_t> const z1{1.0, 2.0};
        ComplexTensor<asymmetric_t> z2;
        z2 << 1.0 + 5.0i, 3.0 - 4.0i, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0;
        ComplexTensor<asymmetric_t> z2ht;
        z2ht << 1.0 - 5.0i, 0.0, 0.0, 3.0 + 4.0i, 0.0, 0.0, 0.0, 0.0, 0.0;

        static_assert(hermitian_transpose(x) == 1.0);
        static_assert(hermitian_transpose(y) == DoubleComplex{1.0, -5.0});
        CHECK((hermitian_transpose(z1) == z1).all());
        CHECK((hermitian_transpose(z2) == z2ht).all());
    }

    SUBCASE("Test average of nan") {
        constexpr DoubleComplex x{1.0, nan};
        constexpr DoubleComplex y{2.0, 2.0};
        constexpr DoubleComplex z{3.0, 5.0};
        DoubleComplex const avg{(x + y + z) / 3.0};
        CHECK(real(avg) == 2.0);
        CHECK(is_nan(imag(avg)));

        ComplexValue<asymmetric_t> const v1{x, x, x};
        ComplexValue<asymmetric_t> const v2{y, y, y};
        ComplexValue<asymmetric_t> const v3{z, z, z};
        ComplexValue<asymmetric_t> const va = (v1 + v2 + v3) / 3.0;
        CHECK((real(va) == 2.0).all());
        CHECK(is_nan(imag(va)));
        auto const mean = mean_val(va);
        CHECK(is_nan(real(mean)));
        CHECK(is_nan(imag(mean)));
    }

    SUBCASE("Test bool update") {
        SUBCASE("after update with true/false, new status is set") {
            bool const orig_value = GENERATE(true, false);
            bool const update_value = GENERATE(true, false);
            CAPTURE(orig_value);
            CAPTURE(update_value);
            bool value = orig_value;
            update_bool(update_value, value);
            CHECK(value == update_value);
        }
        SUBCASE("update with true/false works as expected") {
            bool const orig_value = GENERATE(true, false);
            bool const update_value = GENERATE(true, false);
            CAPTURE(orig_value);
            CAPTURE(update_value);
            bool value = orig_value;
            bool const result = update_bool(update_value, value);
            bool const changed = (value != orig_value);
            CHECK(result == changed);
            CHECK(value == update_value);
        }
        SUBCASE("na_IntS does not change the value") {
            bool const orig_value = GENERATE(true, false);
            CAPTURE(orig_value);
            bool value = orig_value;
            CHECK_FALSE(update_bool(na_IntS, value));
            CHECK(value == orig_value);
        }
        SUBCASE("providing a valid boolean IntS will be equivalent to updating with a bool") {
            bool const orig_value = GENERATE(true, false);
            IntS new_value = GENERATE(IntS{0}, IntS{1}); // other values are excluded by `assert`
            CAPTURE(orig_value);
            CAPTURE(new_value);
            REQUIRE(new_value != na_IntS);
            auto const bool_new_value = static_cast<bool>(new_value);

            bool value = orig_value;
            bool ref_value = orig_value;
            CHECK(update_bool(new_value, value) == update_bool(bool_new_value, ref_value));
            CHECK(value == ref_value);
        }
    }

    SUBCASE("Test RealValue update - sym") {
        constexpr RealValue<symmetric_t> update_1 = nan;
        constexpr RealValue<symmetric_t> update_2 = 2.0;
        constexpr double scalar = 3.0;

        RealValue<symmetric_t> value = 1.0;
        CHECK(value == 1.0);

        update_real_value<symmetric_t>(update_1, value, scalar);
        CHECK(value == 1.0);

        update_real_value<symmetric_t>(update_2, value, scalar);
        CHECK(value == 6.0);
    }

    SUBCASE("Test RealValue update - asym") {
        RealValue<asymmetric_t> const vec_update_1{nan, nan, nan};
        RealValue<asymmetric_t> const vec_update_2{nan, nan, 2.0};
        constexpr double scalar = 3.0;

        RealValue<asymmetric_t> vec{1.0, nan, nan};
        CHECK(vec(0) == 1.0);
        CHECK(is_nan(vec(1)));
        CHECK(is_nan(vec(2)));

        update_real_value<asymmetric_t>(vec_update_1, vec, scalar);
        CHECK(vec(0) == 1.0);
        CHECK(is_nan(vec(1)));
        CHECK(is_nan(vec(2)));

        update_real_value<asymmetric_t>(vec_update_2, vec, scalar);
        CHECK(vec(0) == 1.0);
        CHECK(is_nan(vec(1)));
        CHECK(vec(2) == 6.0);
    }
    SUBCASE("phase_mod_2pi") {
        auto const check = [](double value) {
            CAPTURE(value);
            CHECK_GE(value, -pi);
            CHECK_LE(value, pi);
            if (value != pi && value != -pi) {
                CHECK(phase_mod_2pi(value) == doctest::Approx(value));
            }
        };
        auto const check_asym = [&check](RealValue<asymmetric_t> const& value) {
            for (Idx i : {0, 1, 2}) {
                CAPTURE(i);
                check(value(i));
            }
        };
        check(phase_mod_2pi(0.0));
        check(phase_mod_2pi(2.0 * pi));
        check(phase_mod_2pi(2.0 * pi + 1.0));
        check(phase_mod_2pi(-1.0));
        check(phase_mod_2pi(-pi));
        check(phase_mod_2pi(pi));
        check(phase_mod_2pi(-3.0 * pi));
        check(phase_mod_2pi(3.0 * pi));
        check(phase_mod_2pi(pi * (1.0 + std::numeric_limits<double>::epsilon())));
        check(phase_mod_2pi(pi * (1.0 - std::numeric_limits<double>::epsilon())));
        check(phase_mod_2pi(-pi * (1.0 + std::numeric_limits<double>::epsilon())));
        check(phase_mod_2pi(-pi * (1.0 - std::numeric_limits<double>::epsilon())));

        check_asym(phase_mod_2pi(RealValue<asymmetric_t>{0.0, 2.0 * pi, 2.0 * pi + 1.0}));
        check_asym(phase_mod_2pi(RealValue<asymmetric_t>{0.0, 2.0 * pi, 2.0 * pi + 1.0}));
        check_asym(phase_mod_2pi(RealValue<asymmetric_t>{0.0, 2.0 * pi, 2.0 * pi + 1.0}));
    }
}

TEST_CASE("Three phase tensor - braced vector is a diagonal tensor") {
    // RealTensor{{x, y, z}} builds a vector and then the diagonal tensor (used by the PV-node Jacobian)
    RealTensor<asymmetric_t> const tensor{{1.0, 2.0, 3.0}};
    for (Idx const r : IdxRange{3}) {
        for (Idx const c : IdxRange{3}) {
            CHECK(tensor(r, c) == (r == c ? static_cast<double>(r + 1) : 0.0));
        }
    }
    ComplexValue<asymmetric_t> const rotated{DoubleComplex{1.0, 0.0}};
    CHECK(rotated(0) == DoubleComplex{1.0, 0.0});
    CHECK(rotated(1) == DoubleComplex{1.0, 0.0} * a2);
    CHECK(rotated(2) == DoubleComplex{1.0, 0.0} * a);
}

TEST_CASE("Three phase tensor - compound assignment with own coefficient, shape-checked assignment") {
    // the scalar operand is read before the array is changed (it may be one of its coefficients)
    RealValue<asymmetric_t> v{2.0, 4.0, 6.0};
    v /= v(0);
    CHECK(v(0) == 1.0);
    CHECK(v(1) == 2.0);
    CHECK(v(2) == 3.0);
    ComplexValue<asymmetric_t> w{DoubleComplex{1.0, 1.0}, DoubleComplex{2.0, 0.0}, DoubleComplex{3.0, 0.0}};
    w -= w(0);
    CHECK(w(0) == DoubleComplex{0.0, 0.0});
    CHECK(w(1) == DoubleComplex{1.0, -1.0});
    CHECK(w(2) == DoubleComplex{2.0, -1.0});

    // assigning a vector to a tensor is a shape error, not a diagonal tensor
    static_assert(!std::is_assignable_v<RealTensor<asymmetric_t>&, RealValue<asymmetric_t> const&>);
    static_assert(!std::is_assignable_v<ComplexTensor<asymmetric_t>&, ComplexValue<asymmetric_t> const&>);
    static_assert(std::is_assignable_v<RealTensor<asymmetric_t>&, RealTensor<asymmetric_t> const&>);
    static_assert(std::is_assignable_v<RealValue<asymmetric_t>&, RealValue<asymmetric_t> const&>);
}

TEST_CASE("Three phase tensor - complex division at the range limits") {
    using three_phase_tensor::divide;
    for (double const value : {1e-309, 1e-200, 1.0, 1e200, 1e308}) {
        CAPTURE(value);
        DoubleComplex const z{value, value};
        CHECK(std::abs(divide(z, z) - 1.0) < 1e-15);
        CHECK(std::abs(divide(DoubleComplex{value, -value}, z) + 1.0i) < 1e-15);
    }
    // element-wise, against std::complex division
    using Vector = ComplexValue<asymmetric_t>;
    auto const close = [](DoubleComplex q, DoubleComplex ref) { return std::abs(q - ref) <= 1e-15 * std::abs(ref); };
    auto const finite = [](DoubleComplex q) { return std::isfinite(q.real()) && std::isfinite(q.imag()); };

    // fast path: large, small and ordinary magnitudes; / and divide_unchecked agree, so / took the fast path
    Vector const x{DoubleComplex{3e300, 4e300}, DoubleComplex{1e-300, -1e-300}, DoubleComplex{2.0, 0.0}};
    Vector const y{DoubleComplex{1e300, 2e300}, DoubleComplex{2e-300, 1e-300}, DoubleComplex{0.0, 0.5}};
    CHECK((x / y == divide_unchecked(x, y)).all());
    CHECK((x / y(2) == divide_unchecked(x, y(2))).all());
    for (Idx const i : IdxRange{3}) {
        CAPTURE(i);
        CHECK(close((x / y)(i), x(i) / y(i)));
        CHECK(close((x / y(2))(i), x(i) / y(2)));
    }

    // 1e-309 (1/s overflows) and 1e308 (numerator overflows) send the whole array to the safe path
    Vector const z{DoubleComplex{1e-309, 1e-309}, DoubleComplex{1.0, 1.0}, DoubleComplex{1e308, 1e308}};
    Vector const divisor{z};
    Vector const unit = z / divisor;
    Vector const by_tiny = z / z(0);
    CHECK(close(by_tiny(0), 1.0));
    for (Idx const i : IdxRange{3}) {
        CAPTURE(i);
        CHECK(close(unit(i), 1.0));
    }
    CHECK(!finite(by_tiny(1))); // overflow: 1e309
    CHECK(!finite(by_tiny(2)));
    Vector w{z};
    w /= divisor;
    CHECK((w == unit).all());

    // mixed: bad coefficients next to a normal one, which must stay exact. Only what IEEE and both Annex G and Smith's
    // algorithm (MSVC STL) give is checked: non-finite for x / 0, NaN and inf inputs and 0 / 0; 0 for finite / inf.
    constexpr double inf = std::numeric_limits<double>::infinity();
    Vector const n{DoubleComplex{1.0, 1.0}, DoubleComplex{2.0, -1.0}, DoubleComplex{1.0, 1.0}};
    Vector const by_bad = n / Vector{DoubleComplex{}, DoubleComplex{1.0, 1.0}, DoubleComplex{inf, 0.0}};
    CHECK(!finite(by_bad(0)));
    CHECK(close(by_bad(1), n(1) / DoubleComplex{1.0, 1.0}));
    CHECK(by_bad(2) == DoubleComplex{});
    Vector const bad = Vector{DoubleComplex{nan, 0.0}, DoubleComplex{inf, 0.0}, DoubleComplex{}} /
                       Vector{DoubleComplex{1.0, 1.0}, DoubleComplex{1.0, 1.0}, DoubleComplex{}};
    for (Idx const i : IdxRange{3}) {
        CAPTURE(i);
        CHECK(!finite(bad(i)));
    }
}

namespace {
// deterministic, non-symmetric test coefficients
template <class T> constexpr T test_value(Idx r, Idx c, double seed) {
    double const x = std::sin((seed * static_cast<double>(r + 1)) + (0.7 * static_cast<double>(c)));
    if constexpr (std::same_as<T, DoubleComplex>) {
        return T{x, std::cos((0.3 * static_cast<double>(r)) - (seed * static_cast<double>(c + 2)))};
    } else {
        return x;
    }
}
template <class T, int rows, int cols> constexpr auto test_array(double seed) {
    return three_phase_tensor::Array<T, rows, cols>{three_phase_tensor::generate_tag,
                                                    [seed](Idx r, Idx c) { return test_value<T>(r, c, seed); }};
}
template <class T, int rows, int cols>
bool all_close(three_phase_tensor::Array<T, rows, cols> const& x, three_phase_tensor::Array<T, rows, cols> const& y) {
    return std::ranges::all_of(IdxRange{x.size()}, [&](Idx i) { return std::abs(x(i) - y(i)) < 1e-12; });
}

template <class T, int n> void check_fused_products() {
    using three_phase_tensor::Array;
    auto const lhs = test_array<T, n, n>(0.3);
    auto const rhs = test_array<T, n, n>(1.1);
    auto const vector = test_array<T, n, 1>(2.3);
    auto const base = test_array<T, n, n>(-0.4);
    auto const base_vector = test_array<T, n, 1>(-1.9);

    auto matrix = base;
    three_phase_tensor::subtract_product(matrix, lhs, rhs);
    CHECK(all_close(matrix, Array<T, n, n>{base - dot(lhs, rhs)}));
    three_phase_tensor::add_product(matrix, lhs, rhs);
    CHECK(all_close(matrix, base));

    auto column = base_vector;
    three_phase_tensor::subtract_product(column, lhs, vector);
    CHECK(all_close(column, Array<T, n, 1>{base_vector - dot(lhs, vector)}));

    // the reference product, element by element
    Array<T, n, n> const product = dot(lhs, rhs);
    for (Idx const r : IdxRange{n}) {
        for (Idx const c : IdxRange{n}) {
            T expected{};
            for (Idx const k : IdxRange{n}) {
                expected += lhs(r, k) * rhs(k, c);
            }
            CHECK(std::abs(product(r, c) - expected) < 1e-12);
        }
    }

    // into a view
    auto target = base;
    three_phase_tensor::subtract_product(target.template block<n, 1>(0, 1), lhs, vector);
    auto expected = base;
    Array<T, n, 1> const expected_column{expected.col(1)};
    expected.col(1) = Array<T, n, 1>{expected_column - dot(lhs, vector)};
    CHECK(all_close(target, expected));
}
} // namespace

TEST_CASE_TEMPLATE("Fixed array - identity, views and fused products", T, double, DoubleComplex) {
    using three_phase_tensor::Array;

    SUBCASE("Identity and generate") {
        auto const identity = Array<T, 4, 4>::Identity();
        for (Idx const r : IdxRange{4}) {
            for (Idx const c : IdxRange{4}) {
                CHECK(identity(r, c) == (r == c ? T{1.0} : T{}));
            }
        }
        auto const generated = test_array<T, 3, 2>(0.5);
        CHECK(generated(2, 1) == test_value<T>(2, 1, 0.5));
    }

    SUBCASE("Row, column and block views") {
        auto matrix = test_array<T, 6, 6>(0.9);
        auto const original = matrix;
        auto block = matrix.template block<2, 3>(1, 2);
        CHECK(block(1, 2) == original(2, 4));
        block(0, 0) = T{7.0};
        CHECK(matrix(1, 2) == T{7.0});

        auto row = matrix.row(4);
        CHECK(row(0, 5) == original(4, 5));
        row = T{3.0};
        CHECK(matrix(4, 0) == T{3.0});
        CHECK(matrix(4, 5) == T{3.0});
        CHECK(matrix(3, 5) == original(3, 5));

        // hermitian transpose of one block into another
        auto square = test_array<T, 4, 4>(1.3);
        auto const square_original = square;
        square.template block<2, 2>(0, 2) = hermitian_transpose(square.template block<2, 2>(2, 0));
        CHECK(square(0, 3) == conj(square_original(3, 0)));
        CHECK(square(1, 2) == conj(square_original(2, 1)));
        CHECK(square(2, 0) == square_original(2, 0));
    }

    SUBCASE("Rectangular dot") {
        auto const lhs = test_array<T, 2, 3>(0.2);
        auto const rhs = test_array<T, 3, 4>(0.8);
        auto const product = dot(lhs, rhs);
        static_assert(std::same_as<std::remove_cvref_t<decltype(product)>, Array<T, 2, 4>>);
        CHECK(std::abs(product(1, 3) - ((lhs(1, 0) * rhs(0, 3)) + (lhs(1, 1) * rhs(1, 3)) + (lhs(1, 2) * rhs(2, 3)))) <
              1e-12);
    }

    SUBCASE("Fused products") {
        check_fused_products<T, 2>();
        check_fused_products<T, 3>();
        check_fused_products<T, 4>();
        check_fused_products<T, 6>();
        check_fused_products<T, 12>();
    }
}

} // namespace power_grid_model
