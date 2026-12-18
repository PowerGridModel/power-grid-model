// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "common.hpp"
#include "counting_iterator.hpp"
#include "fixed_array.hpp" // IWYU pragma: export

#include <cassert>
#include <cmath>
#include <complex>
#include <concepts>
#include <cstddef>
#include <type_traits>
#include <utility>
#include <vector>

namespace power_grid_model {

// enable scalar
template <class T>
concept scalar_value = std::same_as<T, double> || std::same_as<T, DoubleComplex>;

namespace three_phase_tensor {

template <scalar_value T> using Vector = Array<T, 3, 1>;
template <scalar_value T> using Tensor = Array<T, 3, 3>;
template <scalar_value T> using Tensor4 = Array<T, 4, 4>;

template <scalar_value T> class DiagonalTensor {
  public:
    using Scalar = T;
    using custom_array_tag = void;
    using diagonal_tag = void;
    static constexpr int RowsAtCompileTime = 3;
    static constexpr int ColsAtCompileTime = 3;
    constexpr DiagonalTensor() = default;
    explicit constexpr DiagonalTensor(T const& x) : diagonal_{std::piecewise_construct, x} {}
    explicit constexpr DiagonalTensor(Vector<T> const& v) : diagonal_{v} {}
    constexpr T operator()(Idx r, Idx c) const { return r == c ? diagonal_(r) : T{}; }

  private:
    Vector<T> diagonal_{};
};
} // namespace three_phase_tensor

// three phase vector and tensor
template <symmetry_tag sym>
using RealTensor = std::conditional_t<is_symmetric_v<sym>, double, three_phase_tensor::Tensor<double>>;
template <symmetry_tag sym>
using ComplexTensor = std::conditional_t<is_symmetric_v<sym>, DoubleComplex, three_phase_tensor::Tensor<DoubleComplex>>;
using ComplexTensor4 = three_phase_tensor::Tensor4<DoubleComplex>;

template <symmetry_tag sym>
using RealDiagonalTensor = std::conditional_t<is_symmetric_v<sym>, double, three_phase_tensor::DiagonalTensor<double>>;
template <symmetry_tag sym>
using ComplexDiagonalTensor =
    std::conditional_t<is_symmetric_v<sym>, DoubleComplex, three_phase_tensor::DiagonalTensor<DoubleComplex>>;
template <symmetry_tag sym>
using RealValue = std::conditional_t<is_symmetric_v<sym>, double, three_phase_tensor::Vector<double>>;
template <symmetry_tag sym>
using ComplexValue = std::conditional_t<is_symmetric_v<sym>, DoubleComplex, three_phase_tensor::Vector<DoubleComplex>>;

// asserts to ensure alignment
static_assert(sizeof(RealTensor<asymmetric_t>) == sizeof(double[9]));   // NOLINT(hicpp-avoid-c-arrays)
static_assert(alignof(RealTensor<asymmetric_t>) == alignof(double[9])); // NOLINT(hicpp-avoid-c-arrays)
static_assert(std::is_standard_layout_v<RealTensor<asymmetric_t>>);
static_assert(std::is_trivially_destructible_v<RealTensor<asymmetric_t>>);
static_assert(sizeof(ComplexTensor<asymmetric_t>) == sizeof(double[18]));   // NOLINT(hicpp-avoid-c-arrays)
static_assert(alignof(ComplexTensor<asymmetric_t>) >= alignof(double[18])); // NOLINT(hicpp-avoid-c-arrays)
static_assert(std::is_standard_layout_v<ComplexTensor<asymmetric_t>>);
static_assert(std::is_trivially_destructible_v<ComplexTensor<asymmetric_t>>);
static_assert(sizeof(RealValue<asymmetric_t>) == sizeof(double[3]));   // NOLINT(hicpp-avoid-c-arrays)
static_assert(alignof(RealValue<asymmetric_t>) == alignof(double[3])); // NOLINT(hicpp-avoid-c-arrays)
static_assert(std::is_standard_layout_v<RealValue<asymmetric_t>>);
static_assert(std::is_trivially_destructible_v<RealValue<asymmetric_t>>);
static_assert(sizeof(ComplexValue<asymmetric_t>) == sizeof(double[6]));   // NOLINT(hicpp-avoid-c-arrays)
static_assert(alignof(ComplexValue<asymmetric_t>) >= alignof(double[6])); // NOLINT(hicpp-avoid-c-arrays)
static_assert(std::is_standard_layout_v<ComplexValue<asymmetric_t>>);
static_assert(std::is_trivially_destructible_v<ComplexValue<asymmetric_t>>);

// enabler
template <class T>
concept column_vector = (T::ColsAtCompileTime == 1);
template <class T>
concept rk2_tensor =
    (static_cast<Idx>(T::RowsAtCompileTime) == static_cast<Idx>(T::ColsAtCompileTime)); // rank 2 tensor
template <class T>
concept column_vector_or_tensor = column_vector<T> || rk2_tensor<T>;

// piecewise factory construction for complex vector
template <symmetry_tag sym = asymmetric_t> constexpr ComplexValue<sym> piecewise_complex_value(DoubleComplex const& x) {
    if constexpr (is_symmetric_v<sym>) {
        return x;
    } else {
        return ComplexValue<asymmetric_t>{std::piecewise_construct, x};
    }
}

template <column_vector A> constexpr ComplexValue<asymmetric_t> piecewise_complex_value(A const& x) { return x; }

// piecewise factory construction for complex vector
constexpr ComplexValue<asymmetric_t> piecewise_complex_value(ComplexValue<asymmetric_t> const& x) { return x; }

// basic operations
using std::arg;
using std::conj;
using std::imag;
using std::real;
using three_phase_tensor::arg;
using three_phase_tensor::conj;
using three_phase_tensor::imag;
using three_phase_tensor::real;
// opt-in fast quotient (sym and asym) for divisors known to be non-zero and of normal size
using three_phase_tensor::divide_unchecked;

// abs
template <std::floating_point Float> constexpr Float cabs(Float x) { return std::abs(x); }
template <std::floating_point Float> constexpr Float abs2(Float x) { return x * x; }
template <std::floating_point Float> constexpr Float cabs(std::complex<Float> const& x) {
    return std::sqrt(std::norm(x));
}
template <std::floating_point Float> constexpr Float abs2(std::complex<Float> const& x) { return std::norm(x); }

template <three_phase_tensor::custom_array A> constexpr auto cabs(A const& x) {
    return three_phase_tensor::transform(x, [](auto const& value) { return cabs(value); });
}

// phase_shift(x) = e^{i arg(x)} = x / |x| // NOSONAR(S125)
template <std::floating_point Float> constexpr std::complex<Float> phase_shift(std::complex<Float> const x) {
    if (auto const abs_x = cabs(x); abs_x > 0.0) {
        return x / abs_x;
    }
    return std::complex<Float>{1.0};
}
constexpr ComplexValue<asymmetric_t> phase_shift(ComplexValue<asymmetric_t> const& m) {
    return {phase_shift(m(0)), phase_shift(m(1)), phase_shift(m(2))};
}

// arg(e^(i * phase)) = phase (mod 2pi). By convention restrict to [-pi, pi].
template <std::floating_point Float> constexpr auto phase_mod_2pi(Float phase) {
    return RealValue<symmetric_t>{arg(std::complex<Float>{exp(std::complex<Float>{Float{0.0}, phase})})};
}
constexpr auto phase_mod_2pi(RealValue<asymmetric_t> const& phase) {
    return RealValue<asymmetric_t>{arg(ComplexValue<asymmetric_t>{exp(1.0i * phase)})};
}

// calculate kron product of two vector
template <std::floating_point Float> constexpr Float vector_outer_product(Float x, Float y) { return x * y; }
template <std::floating_point Float>
constexpr std::complex<Float> vector_outer_product(std::complex<Float> x, std::complex<Float> y) {
    return x * y;
}
template <column_vector A, column_vector B>
    requires(three_phase_tensor::custom_array<A> || three_phase_tensor::custom_array<B>)
constexpr auto vector_outer_product(A const& x, B const& y) {
    using T = std::remove_cvref_t<decltype(x(0) * y(0))>;
    three_phase_tensor::Array<T, A::RowsAtCompileTime, B::RowsAtCompileTime> result;
    for (Idx const c : IdxRange{B::RowsAtCompileTime}) {
        for (Idx const r : IdxRange{A::RowsAtCompileTime}) {
            result(r, c) = three_phase_tensor::multiply(x(r), y(c));
        }
    }
    return result;
}

// calculate matrix multiply, dot
template <std::floating_point Float> constexpr Float dot(Float x, Float y) { return x * y; }
template <std::floating_point Float>
constexpr std::complex<Float> dot(std::complex<Float> const& x, std::complex<Float> const& y) {
    return x * y;
}

template <scalar_value... T> constexpr auto dot(T const&... x) { return (... * x); }

template <three_phase_tensor::array_like A, three_phase_tensor::array_like B>
    requires(three_phase_tensor::custom_array<A> || three_phase_tensor::custom_array<B>) &&
            (A::ColsAtCompileTime == B::RowsAtCompileTime)
constexpr auto dot(A const& x, B const& y) {
    using T = std::remove_cvref_t<decltype(x(0, 0) * y(0, 0))>;
    three_phase_tensor::Array<T, A::RowsAtCompileTime, B::ColsAtCompileTime> result;
    for (Idx const c : IdxRange{B::ColsAtCompileTime}) {
        for (Idx const r : IdxRange{A::RowsAtCompileTime}) {
            if constexpr (requires { typename A::diagonal_tag; }) {
                result(r, c) = three_phase_tensor::multiply(x(r, r), y(r, c));
            } else if constexpr (requires { typename B::diagonal_tag; }) {
                result(r, c) = three_phase_tensor::multiply(x(r, c), y(c, c));
            } else {
                auto value = three_phase_tensor::multiply(x(r, 0), y(0, c));
                for (Idx const k : IdxRange{1, A::ColsAtCompileTime}) {
                    value += three_phase_tensor::multiply(x(r, k), y(k, c));
                }
                result(r, c) = value;
            }
        }
    }
    return result;
}

template <column_vector_or_tensor A, column_vector_or_tensor B, column_vector_or_tensor... Rest>
    requires(sizeof...(Rest) > 0 && (three_phase_tensor::custom_array<A> || three_phase_tensor::custom_array<B> ||
                                     (three_phase_tensor::custom_array<Rest> || ...)))
constexpr auto dot(A const& x, B const& y, Rest const&... rest) {
    return dot(dot(x, y), rest...);
}

// max of a vector
template <std::floating_point Float> constexpr Float max_val(Float val) { return val; }
template <three_phase_tensor::custom_array A> constexpr auto max_val(A const& value) { return value.maxCoeff(); }

// function to sum rows of tensor
template <three_phase_tensor::custom_array A>
    requires rk2_tensor<A>
constexpr auto sum_row(A const& value) {
    three_phase_tensor::Array<typename A::Scalar, A::RowsAtCompileTime, 1> result;
    for (Idx const r : IdxRange{A::RowsAtCompileTime}) {
        result(r) = value(r, 0);
        for (Idx const c : IdxRange{1, A::ColsAtCompileTime}) {
            result(r) += value(r, c);
        }
    }
    return result;
}
template <typename T>
    requires std::floating_point<T> || std::same_as<T, DoubleComplex>
constexpr T sum_row(T d) {
    return d;
}

// function to sum vector
template <three_phase_tensor::custom_array A> constexpr auto sum_val(A const& value) { return value.sum(); }
// overload for floating-point and complex
template <std::floating_point Float> constexpr Float sum_val(Float d) { return d; }
template <std::floating_point Float> constexpr std::complex<Float> sum_val(std::complex<Float> const& z) { return z; }

// function to mean vector
template <three_phase_tensor::custom_array A> constexpr auto mean_val(A const& value) { return value.mean(); }
template <std::floating_point Float> constexpr std::complex<Float> mean_val(std::complex<Float> const& z) { return z; }
template <std::floating_point Float> constexpr Float mean_val(Float z) { return z; }

template <symmetry_tag sym, class T> constexpr auto process_mean_val(T const& m) {
    if constexpr (is_symmetric_v<sym>) {
        return mean_val(m);
    } else {
        return m;
    }
}

constexpr auto as_diag(std::floating_point auto x) { return x; }
template <three_phase_tensor::custom_array A>
    requires column_vector<A>
constexpr auto as_diag(A const& x) {
    return three_phase_tensor::DiagonalTensor<typename A::Scalar>{three_phase_tensor::Vector<typename A::Scalar>{x}};
}

// diagonal multiply
template <column_vector A, rk2_tensor B, column_vector C>
    requires(three_phase_tensor::custom_array<A> || three_phase_tensor::custom_array<B> ||
             three_phase_tensor::custom_array<C>)
constexpr auto diag_mult(A const& x, B const& y, C const& z) {
    static_assert(A::RowsAtCompileTime == B::RowsAtCompileTime && C::RowsAtCompileTime == B::ColsAtCompileTime);
    using T = std::remove_cvref_t<decltype(x(0) * y(0, 0) * z(0))>;
    three_phase_tensor::Array<T, B::RowsAtCompileTime, B::ColsAtCompileTime> result;
    for (Idx const c : IdxRange{B::ColsAtCompileTime}) {
        for (Idx const r : IdxRange{B::RowsAtCompileTime}) {
            result(r, c) = three_phase_tensor::multiply(three_phase_tensor::multiply(x(r), y(r, c)), z(c));
        }
    }
    return result;
}
// floating-point overload
template <std::floating_point Float> constexpr auto diag_mult(Float x, Float y, Float z) { return x * y * z; }

// calculate positive sequence
constexpr auto pos_seq(DoubleComplex const& val) { return val; }
template <three_phase_tensor::custom_array A> constexpr DoubleComplex pos_seq(A const& val) {
    using three_phase_tensor::multiply;
    return (val(0) + multiply(a, val(1)) + multiply(a2, val(2))) / 3.0;
}

// inverse of tensor
template <std::floating_point Float> constexpr auto inv(Float val) { return Float{1.0} / val; }
template <std::floating_point Float> constexpr auto inv(std::complex<Float> const& val) { return Float{1.0} / val; }
constexpr auto inv(ComplexTensor<asymmetric_t> const& val) {
    using three_phase_tensor::divide;
    using three_phase_tensor::multiply;
    ComplexTensor<asymmetric_t> result;
    for (Idx const c : IdxRange{3}) {
        for (Idx const r : IdxRange{3}) {
            result(r, c) = multiply(val((c + 1) % 3, (r + 1) % 3), val((c + 2) % 3, (r + 2) % 3)) -
                           multiply(val((c + 1) % 3, (r + 2) % 3), val((c + 2) % 3, (r + 1) % 3));
        }
    }
    auto const determinant =
        multiply(val(0, 0), result(0, 0)) + multiply(val(0, 1), result(1, 0)) + multiply(val(0, 2), result(2, 0));
    return result * divide(DoubleComplex{1.0}, determinant);
}

// add_diag
template <std::floating_point Float> constexpr void add_diag(Float& x, Float y) { x += y; }
template <std::floating_point Float> constexpr void add_diag(std::complex<Float>& x, std::complex<Float> const& y) {
    x += y;
}
// x is an array or a view temporary: written through, not forwarded
template <class A, column_vector B>
    requires three_phase_tensor::custom_array<std::remove_cvref_t<A>>
// NOLINTNEXTLINE(cppcoreguidelines-missing-std-forward)
constexpr void add_diag(A&& x, B const& y) {
    for (Idx const i : IdxRange{std::remove_cvref_t<A>::RowsAtCompileTime}) {
        x(i, i) += y(i);
    }
}

// zero tensor
template <symmetry_tag sym> inline constexpr ComplexTensor<sym> zero_tensor = ComplexTensor<sym>{0.0};

// inverse symmetric param
template <std::floating_point Float>
constexpr std::pair<std::complex<Float>, std::complex<Float>> inv_sym_param(std::complex<Float> const& s,
                                                                            std::complex<Float> const& m) {
    std::complex<Float> const det_1 = Float{1} / (s * s + s * m - Float{2} * m * m);
    return {(s + m) * det_1, -m * det_1};
}

// is nan
template <three_phase_tensor::custom_array A> constexpr bool is_nan(A const& x) { return x.isNaN().all(); }
constexpr bool is_nan(std::floating_point auto x) { return std::isnan(x); }
template <std::floating_point Float> constexpr bool is_nan(std::complex<Float> const& x) {
    return is_nan(x.real()) || is_nan(x.imag());
}
constexpr bool is_nan(ID x) { return x == na_IntID; }
constexpr bool is_nan(IntS x) { return x == na_IntS; }
template <class Enum>
    requires std::same_as<std::underlying_type_t<Enum>, IntS>
constexpr bool is_nan(Enum x) {
    return std::to_underlying(x) == na_IntS;
}
constexpr bool is_nan(Idx x) { return x == na_Idx; }

// is normal
constexpr auto is_normal(std::floating_point auto value) { return std::isnormal(value); }
template <std::floating_point Float> constexpr auto is_normal(std::complex<Float> const& value) {
    if (value.real() == Float{0}) {
        return is_normal(value.imag());
    }
    if (value.imag() == Float{0}) {
        return is_normal(value.real());
    }
    return is_normal(value.real()) && is_normal(value.imag());
}
template <three_phase_tensor::custom_array A> constexpr bool is_normal(A const& value) {
    return is_normal(value(0)) && is_normal(value(1)) && is_normal(value(2));
}

// isinf
constexpr auto is_inf(std::floating_point auto value) { return std::isinf(value); }
constexpr auto is_inf(RealValue<asymmetric_t> const& value) {
    return is_inf(value(0)) || is_inf(value(1)) || is_inf(value(2));
}

// any_zero
template <std::floating_point Float> constexpr auto any_zero(Float value) { return value == Float{0}; }
constexpr auto any_zero(RealValue<asymmetric_t> const& value) { return (value == RealValue<asymmetric_t>{0.0}).any(); }

// all_zero
template <std::floating_point Float> constexpr auto all_zero(Float value) { return value == Float{0}; }
constexpr auto all_zero(RealValue<asymmetric_t> const& value) { return (value == RealValue<asymmetric_t>{0.0}).all(); }

// update boolean values
//
// return true if the current value was changed
constexpr bool update_bool(bool new_value, bool& value) {
    if (new_value == value) {
        return false;
    }
    value = new_value;
    return true;
}
// update boolean values (na_IntS-aware)
//
// the value is only updated when the update value is not nan
//
// return true if the current value was changed
constexpr bool update_bool(IntS new_value, bool& value) {
    if (new_value == na_IntS) {
        return false;
    }
    assert(new_value == IntS{0} || new_value == IntS{1});
    return update_bool(static_cast<bool>(new_value), value);
}
// update real values
//
// RealValue is only updated when the update value is not nan
//
// symmetric:  update 1.0 with nan -> 1.0
//             update 1.0 with 2.0 -> 2.0
//
// asymmetric: update [1.0, nan, nan] with [nan, nan, 2.0] -> [1.0, nan, 2.0]
//
// The function assumes that the current value is normalized and new value should be normalized with scalar
template <symmetry_tag sym, class Proxy>
// NOLINTNEXTLINE(cppcoreguidelines-missing-std-forward)
constexpr void update_real_value(RealValue<sym> const& new_value, Proxy&& current_value,
                                 RealValue<symmetric_t> scalar) {
    if constexpr (is_symmetric_v<sym>) {
        if (!is_nan(new_value)) {
            current_value = scalar * new_value;
        }
    } else {
        for (size_t i = 0; i != 3; ++i) {
            if (!is_nan(new_value(i))) {
                current_value(i) = scalar * new_value(i);
            }
        }
    }
}

// update a value if the existing value is not nan
//
// contrary to update_real_value, this function retains nan in the target
template <typename T> constexpr void set_if_not_nan(T& target, T const& value) {
    if (!is_nan(target)) {
        target = value;
    }
};
constexpr void set_if_not_nan(RealValue<asymmetric_t>& target, RealValue<asymmetric_t> const& value) {
    for (Idx i = 0; i != 3; ++i) {
        set_if_not_nan(target(i), value(i));
    }
};

// symmetric component matrix
constexpr ComplexTensor<asymmetric_t> get_sym_matrix() {
    ComplexTensor<asymmetric_t> m;
    m << 1.0, 1.0, 1.0, 1.0, a2, a, 1.0, a, a2;
    return m;
}
constexpr ComplexTensor<asymmetric_t> get_sym_matrix_inv() {
    ComplexTensor<asymmetric_t> m;
    m << 1.0, 1.0, 1.0, 1.0, a, a2, 1.0, a2, a;
    m /= 3.0;
    return m;
}

// conjugate (hermitian) transpose
template <std::floating_point Float> constexpr std::complex<Float> hermitian_transpose(std::complex<Float> const& z) {
    return conj(z);
}
template <std::floating_point Float> constexpr Float hermitian_transpose(Float x) { return x; }
template <three_phase_tensor::custom_array A>
    requires rk2_tensor<A>
constexpr auto hermitian_transpose(A const& x) {
    three_phase_tensor::Array<typename A::Scalar, A::ColsAtCompileTime, A::RowsAtCompileTime> result;
    for (Idx const c : IdxRange{A::ColsAtCompileTime}) {
        for (Idx const r : IdxRange{A::RowsAtCompileTime}) {
            result(c, r) = hermitian_transpose(x(r, c));
        }
    }
    return result;
}

// vector of values
template <symmetry_tag sym> using RealValueVector = std::vector<RealValue<sym>>;
template <symmetry_tag sym> using ComplexValueVector = std::vector<ComplexValue<sym>>;
template <symmetry_tag sym> using RealTensorVector = std::vector<RealTensor<sym>>;
template <symmetry_tag sym> using ComplexTensorVector = std::vector<ComplexTensor<sym>>;

} // namespace power_grid_model
