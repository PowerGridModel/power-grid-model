// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "common.hpp"
#include "counting_iterator.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <complex>
#include <concepts>
#include <cstddef>
#include <functional>
#include <limits>
#include <ranges>
#include <type_traits>
#include <utility>

namespace power_grid_model::three_phase_tensor {

template <class A>
concept array_like = requires(A const& a) {
    typename A::Scalar;
    A::RowsAtCompileTime;
    A::ColsAtCompileTime;
    a(0, 0);
};

template <class A>
concept custom_array = array_like<A> && requires { typename A::custom_array_tag; };

// Textbook complex product: std::complex operator* may add Annex G NaN handling and an out-of-line call that blocks
// inlining.
constexpr DoubleComplex multiply(DoubleComplex const& x, DoubleComplex const& y) {
    return {(x.real() * y.real()) - (x.imag() * y.imag()), (x.real() * y.imag()) + (x.imag() * y.real())};
}
template <class A, class B> constexpr auto multiply(A const& a, B const& b) { return a * b; }
struct multiplies {
    template <class A, class B> constexpr auto operator()(A const& a, B const& b) const { return multiply(a, b); }
};

// Complex quotient with both operands scaled by 1 / s, s = max(|re|, |im|) of the divisor, so that no intermediate
// product or sum overflows for huge operands. Branch-free, but inf/NaN if 1 / s overflows (s < ~5.6e-308) or the
// inputs are not finite.
constexpr DoubleComplex divide_unchecked(DoubleComplex const& x, DoubleComplex const& y) {
    double const inv_scale = 1.0 / std::max(std::abs(y.real()), std::abs(y.imag()));
    double const yr = y.real() * inv_scale;
    double const yi = y.imag() * inv_scale;
    double const inv_norm = 1.0 / ((yr * yr) + (yi * yi));
    double const xr = x.real() * inv_scale;
    double const xi = x.imag() * inv_scale;
    return {((xr * yr) + (xi * yi)) * inv_norm, ((xi * yr) - (xr * yi)) * inv_norm};
}
constexpr double divide_unchecked(double x, double y) { return x / y; }
// divide_unchecked, with a fallback to std::complex division if its result is not finite. Scalar use (inv) only:
// arrays check once per array in operator/.
constexpr DoubleComplex divide(DoubleComplex const& x, DoubleComplex const& y) {
    DoubleComplex const result = divide_unchecked(x, y);
    // false for inf and NaN. One non-short-circuit test, so that [[likely]] covers the whole condition.
    constexpr double max = std::numeric_limits<double>::max();
    bool finite = std::abs(result.real()) <= max;
    finite &= std::abs(result.imag()) <= max;
    if (finite) [[likely]] {
        return result;
    }
    return x / y;
}
template <class A, class B> constexpr auto divide(A const& a, B const& b) { return a / b; }
struct divides {
    template <class A, class B> constexpr auto operator()(A const& a, B const& b) const { return divide(a, b); }
};

template <class T, int Rows, int Cols> class Array;
// tag of the Array constructor that applies a function to every coefficient of an array of the same shape
struct transform_t {
    explicit transform_t() = default;
};
inline constexpr transform_t transform_tag{};
// tag of the Array constructor that sets every coefficient (r, c) to f(r, c)
struct generate_t {
    explicit generate_t() = default;
};
inline constexpr generate_t generate_tag{};
template <class T, int Rows, int Cols, int Stride> class ArrayView;

// Owning arrays have their own storage: they never partially overlap another array.
template <class A> constexpr bool is_owning_array_v = false;
template <class T, int Rows, int Cols> constexpr bool is_owning_array_v<Array<T, Rows, Cols>> = true;

// Result built in the member initialiser: keeps coefficients in registers and lets MSVC inline the kernel.
template <array_like A, class F> constexpr auto transform(A const& a, F f) {
    using T = std::remove_cvref_t<decltype(f(a(0, 0)))>;
    return Array<T, A::RowsAtCompileTime, A::ColsAtCompileTime>{transform_tag, a, f};
}

template <class A> constexpr decltype(auto) coefficient(A const& a, Idx r, Idx c) {
    if constexpr (array_like<A>) {
        return a(r, c);
    } else {
        return a;
    }
}

template <class A> using coefficient_t = std::remove_cvref_t<decltype(coefficient(std::declval<A const&>(), 0, 0))>;

// Branch-free (no short-circuit) and vectorisable: NaN compares false.
template <array_like A>
    requires std::same_as<typename A::Scalar, DoubleComplex>
constexpr bool all_finite(A const& a) {
    constexpr double max = std::numeric_limits<double>::max();
    bool result = true;
    for (Idx const c : IdxRange{A::ColsAtCompileTime}) {
        for (Idx const r : IdxRange{A::RowsAtCompileTime}) {
            result &= std::abs(a(r, c).real()) <= max;
            result &= std::abs(a(r, c).imag()) <= max;
        }
    }
    return result;
}

template <class A, class B>
concept array_operands = (custom_array<A> || custom_array<B>) &&
                         (array_like<A> || std::is_arithmetic_v<A> || std::same_as<A, DoubleComplex>) &&
                         (array_like<B> || std::is_arithmetic_v<B> || std::same_as<B, DoubleComplex>);

template <class A, class B, class F>
    requires array_operands<A, B>
constexpr auto transform(A const& a, B const& b, F f) {
    using Shape = std::conditional_t<array_like<A>, A, B>;
    if constexpr (array_like<A> && array_like<B>) {
        static_assert(A::RowsAtCompileTime == B::RowsAtCompileTime && A::ColsAtCompileTime == B::ColsAtCompileTime);
    }
    using T = std::remove_cvref_t<decltype(f(coefficient(a, 0, 0), coefficient(b, 0, 0)))>;
    Array<T, Shape::RowsAtCompileTime, Shape::ColsAtCompileTime> result;
    for (Idx const c : IdxRange{Shape::ColsAtCompileTime}) {
        for (Idx const r : IdxRange{Shape::RowsAtCompileTime}) {
            result(r, c) = f(coefficient(a, r, c), coefficient(b, r, c));
        }
    }
    return result;
}

template <class T, int Rows, int Cols> class ArrayOperations {
  public:
    using Scalar = T;
    using custom_array_tag = void;
    static constexpr int RowsAtCompileTime = Rows;
    static constexpr int ColsAtCompileTime = Cols;

    static constexpr Idx size() { return Idx{Rows} * Cols; }
    // self is a forwarding reference: views are often temporaries that are written through
    constexpr auto& operator()(this auto&& self, Idx r, Idx c) {
        assert(r >= 0 && r < Rows && c >= 0 && c < Cols);
        return self.coefficient(r, c);
    }
    constexpr auto& operator()(this auto&& self, Idx i) { return self(i % Rows, i / Rows); }
    constexpr auto& operator[](this auto&& self, Idx i) { return self(i); }

    template <class A> constexpr auto& assign(this auto&& self, A const& value) {
        // Same shape only: Array{value} would otherwise turn a vector into a diagonal tensor (Eigen rejects it too).
        static_assert(A::RowsAtCompileTime == Rows && A::ColsAtCompileTime == Cols, "assignment of a different shape");
        // Evaluate before writing, including overlapping strided views.
        Array<T, Rows, Cols> const copy{value};
        for (Idx const i : IdxRange{size()}) {
            self(i) = copy(i);
        }
        return self;
    }
    // Scalars (copied) and owning arrays cannot partially overlap self: update in place. Views take the safe path.
    template <class A, class F> constexpr auto& update(this auto&& self, A const& value, F f) {
        if constexpr (!array_like<A>) {
            A const scalar = value; // a copy: the scalar may be a coefficient of this array, as in v /= v(0)
            for (Idx const c : IdxRange{Cols}) {
                for (Idx const r : IdxRange{Rows}) {
                    self(r, c) = f(self(r, c), scalar);
                }
            }
            return self;
        } else if constexpr (is_owning_array_v<A>) {
            static_assert(A::RowsAtCompileTime == Rows && A::ColsAtCompileTime == Cols, "update of a different shape");
            for (Idx const c : IdxRange{Cols}) {
                for (Idx const r : IdxRange{Rows}) {
                    self(r, c) = f(self(r, c), value(r, c));
                }
            }
            return self;
        } else {
            return self.assign(transform(self, value, f));
        }
    }
    template <class A> constexpr auto& operator+=(this auto&& self, A const& value) {
        return self.update(value, std::plus{});
    }
    template <class A> constexpr auto& operator-=(this auto&& self, A const& value) {
        return self.update(value, std::minus{});
    }
    template <class A> constexpr auto& operator*=(this auto&& self, A const& value) {
        return self.update(value, multiplies{});
    }
    template <class A> constexpr auto& operator/=(this auto&& self, A const& value) {
        auto const quotient = self / value; // checks the range once for the whole array; complete before writing
        for (Idx const i : IdxRange{size()}) {
            self(i) = quotient(i);
        }
        return self;
    }

    constexpr void setConstant(this auto&& self, T const& value) {
        for (Idx const i : IdxRange{size()}) {
            self(i) = value;
        }
    }
    constexpr void setZero(this auto&& self) { self.setConstant(T{}); }
    constexpr auto real(this auto const& self) {
        return transform(self, [](auto const& x) { return std::real(x); });
    }
    constexpr auto imag(this auto const& self) {
        return transform(self, [](auto const& x) { return std::imag(x); });
    }
    constexpr auto isNaN(this auto const& self) {
        return transform(self, [](auto const& x) { return std::isnan(std::real(x)) || std::isnan(std::imag(x)); });
    }
    constexpr bool all(this auto const& self) {
        return std::ranges::all_of(IdxRange{size()}, [&self](Idx i) { return static_cast<bool>(self(i)); });
    }
    constexpr bool any(this auto const& self) {
        return std::ranges::any_of(IdxRange{size()}, [&self](Idx i) { return static_cast<bool>(self(i)); });
    }
    constexpr T sum(this auto const& self) {
        T result = self(0);
        for (Idx const i : IdxRange{1, size()}) {
            result += self(i);
        }
        return result;
    }
    constexpr T mean(this auto const& self) { return self.sum() / T{static_cast<double>(size())}; }
    constexpr T maxCoeff(this auto const& self) {
        T result = self(0);
        for (Idx const i : IdxRange{1, size()}) {
            result = std::max(result, self(i));
        }
        return result;
    }
    template <array_like A> constexpr bool isApprox(this auto const& self, A const& other, double precision = 1e-12) {
        static_assert(A::RowsAtCompileTime == Rows && A::ColsAtCompileTime == Cols);
        double difference{};
        double left_norm{};
        double right_norm{};
        for (Idx const c : IdxRange{Cols}) {
            for (Idx const r : IdxRange{Rows}) {
                difference += std::norm(self(r, c) - other(r, c));
                left_norm += std::norm(self(r, c));
                right_norm += std::norm(other(r, c));
            }
        }
        return difference <= precision * precision * std::min(left_norm, right_norm);
    }

    template <class Derived> class CommaInitializer {
      public:
        constexpr CommaInitializer(Derived& target, T const& first) : target_{&target} { put(first); }
        CommaInitializer(CommaInitializer const&) = delete;
        CommaInitializer& operator=(CommaInitializer const&) = delete;
        CommaInitializer(CommaInitializer&&) = delete;
        CommaInitializer& operator=(CommaInitializer&&) = delete;
        constexpr ~CommaInitializer() { assert(next_ == size()); }
        constexpr CommaInitializer& operator,(T const& value) {
            put(value);
            return *this;
        }

      private:
        constexpr void put(T const& value) {
            assert(next_ < size());
            (*target_)(next_ / Cols, next_ % Cols) = value;
            ++next_;
        }
        Derived* target_;
        Idx next_{};
    };
    constexpr auto operator<<(this auto&& self, T const& first) {
        return CommaInitializer<std::remove_reference_t<decltype(self)>>{self, first};
    }

  protected:
    constexpr ArrayOperations() = default;
};

template <class T, int Rows, int Cols> class Array : public ArrayOperations<T, Rows, Cols> {
  public:
    constexpr Array() = default;
    static constexpr Array Zero() { return {}; }
    static constexpr Array Identity()
        requires(Rows == Cols)
    {
        return Array{generate_tag, [](Idx r, Idx c) { return r == c ? T{1.0} : T{}; }};
    }
    // f applied to every coefficient of a, in storage (column-major) order; used by transform()
    template <array_like A, class F>
        requires(A::RowsAtCompileTime == Rows && A::ColsAtCompileTime == Cols)
    constexpr Array(transform_t /* tag */, A const& a, F const& f)
        : Array{transform_tag, a, f, std::make_index_sequence<static_cast<std::size_t>(Rows) * Cols>{}} {}
    // f(r, c) for every coefficient, in storage (column-major) order
    template <class F>
        requires std::convertible_to<std::invoke_result_t<F const&, Idx, Idx>, T>
    constexpr Array(generate_t /* tag */, F const& f)
        : Array{generate_tag, f, std::make_index_sequence<static_cast<std::size_t>(Rows) * Cols>{}} {}
    // a complex 3-phase vector from one value: the symmetric phasor (value, value * a^2, value * a)
    explicit constexpr Array(T const& value)
        requires(Rows == 3 && Cols == 1 && std::same_as<T, DoubleComplex>)
        : values_{value, value * a2, value * a} {}
    explicit constexpr Array(T const& value)
        requires((Rows != 3 || Cols != 1 || !std::same_as<T, DoubleComplex>) && (Cols == 1 || Rows == Cols))
    {
        if constexpr (Cols == 1) {
            this->setConstant(value);
        } else {
            for (Idx const i : IdxRange{Rows}) {
                (*this)(i, i) = value;
            }
        }
    }
    explicit constexpr Array(std::piecewise_construct_t /* tag */, T const& value) { this->setConstant(value); }
    constexpr Array(T const& x, T const& y, T const& z)
        requires(Rows == 3 && Cols == 1)
        : values_{x, y, z} {}
    explicit constexpr Array(T const& self, T const& mutual)
        requires(Rows == Cols)
    {
        this->setConstant(mutual);
        for (Idx const i : IdxRange{Rows}) {
            (*this)(i, i) = self;
        }
    }
    template <int C = Cols>
        requires(Rows == C && C > 1)
    explicit constexpr Array(Array<T, Rows, 1> const& diagonal) {
        for (Idx const i : IdxRange{Rows}) {
            (*this)(i, i) = diagonal(i);
        }
    }
    explicit constexpr Array(T const& s1, T const& s2, T const& s3, T const& m12, T const& m13, T const& m23)
        requires(Rows == 3 && Cols == 3)
        : values_{s1, m12, m13, m12, s2, m23, m13, m23, s3} {}
    explicit constexpr Array(T const& s1, T const& s2, T const& s3, T const& s4, T const& m12, T const& m13,
                             T const& m14, T const& m23, T const& m24, T const& m34)
        requires(Rows == 4 && Cols == 4)
        : values_{s1, m12, m13, m14, m12, s2, m23, m24, m13, m23, s3, m34, m14, m24, m34, s4} {}
    template <class A, class B>
        requires(Rows == 3 && Cols == 1 && std::same_as<T, DoubleComplex> && array_like<A> && array_like<B>)
    constexpr Array(A const& real_part, B const& imag_part)
        : values_{T{real_part(0), imag_part(0)}, T{real_part(1), imag_part(1)}, T{real_part(2), imag_part(2)}} {}
    template <array_like A>
        requires(A::RowsAtCompileTime == Rows && A::ColsAtCompileTime == Cols)
    constexpr Array(A const& other) {
        for (Idx const c : IdxRange{Cols}) {
            for (Idx const r : IdxRange{Rows}) {
                (*this)(r, c) = other(r, c);
            }
        }
    }
    template <array_like A>
        requires(A::RowsAtCompileTime == Rows && A::ColsAtCompileTime == Cols)
    constexpr Array& operator=(A const& other) {
        this->assign(other);
        return *this;
    }
    constexpr T& coefficient(Idx r, Idx c) { return values_[c * Rows + r]; }
    constexpr T const& coefficient(Idx r, Idx c) const { return values_[c * Rows + r]; }
    constexpr T* data() { return values_.data(); }
    constexpr T const* data() const { return values_.data(); }
    constexpr auto col(Idx c) & {
        assert(c >= 0 && c < Cols);
        return ArrayView<T, Rows, 1, Rows>{values_.data() + c * Rows};
    }
    constexpr auto row(Idx r) & {
        assert(r >= 0 && r < Rows);
        return ArrayView<T, 1, Cols, Rows>{values_.data() + r};
    }
    // R x C sub-block with top-left coefficient (r, c)
    template <int R, int C> constexpr auto block(Idx r, Idx c) & {
        static_assert(R <= Rows && C <= Cols);
        assert(r >= 0 && r + R <= Rows && c >= 0 && c + C <= Cols);
        return ArrayView<T, R, C, Rows>{values_.data() + c * Rows + r};
    }

  private:
    template <array_like A, class F, std::size_t... i>
    constexpr Array(transform_t /* tag */, A const& a, F const& f, std::index_sequence<i...> /* indices */)
        : values_{f(a(static_cast<Idx>(i % Rows), static_cast<Idx>(i / Rows)))...} {}
    template <class F, std::size_t... i>
    constexpr Array(generate_t /* tag */, F const& f, std::index_sequence<i...> /* indices */)
        : values_{static_cast<T>(f(static_cast<Idx>(i % Rows), static_cast<Idx>(i / Rows)))...} {}

    std::array<T, static_cast<std::size_t>(Rows) * Cols> values_{};
};

template <class T, int Rows, int Cols, int Stride> class ArrayView : public ArrayOperations<T, Rows, Cols> {
  public:
    explicit constexpr ArrayView(T* data) : data_{data} {}
    constexpr ArrayView(ArrayView const&) = default;
    constexpr ArrayView(ArrayView&&) noexcept = default;
    // Assigns coefficients, not the pointer. Self-assignment is safe: assign() copies first.
    // NOLINTNEXTLINE(bugprone-unhandled-self-assignment,cert-oop54-cpp)
    constexpr ArrayView& operator=(ArrayView const& other) {
        this->assign(other);
        return *this;
    }
    constexpr ArrayView& operator=(ArrayView&& other) noexcept { return *this = other; }
    constexpr ~ArrayView() = default;
    template <array_like A>
        requires(A::RowsAtCompileTime == Rows && A::ColsAtCompileTime == Cols)
    constexpr ArrayView& operator=(A const& other) {
        this->assign(other);
        return *this;
    }
    constexpr ArrayView& operator=(T const& value) {
        this->setConstant(value);
        return *this;
    }
    constexpr T& coefficient(Idx r, Idx c) { return data_[c * Stride + r]; }
    constexpr T const& coefficient(Idx r, Idx c) const { return data_[c * Stride + r]; }

  private:
    T* data_;
};

template <class A, class B>
    requires array_operands<A, B>
constexpr auto operator+(A const& a, B const& b) {
    return transform(a, b, std::plus{});
}
template <class A, class B>
    requires array_operands<A, B>
constexpr auto operator-(A const& a, B const& b) {
    return transform(a, b, std::minus{});
}
template <class A, class B>
    requires array_operands<A, B>
constexpr auto operator*(A const& a, B const& b) {
    return transform(a, b, multiplies{});
}
template <class A, class B>
concept complex_operands =
    std::same_as<coefficient_t<A>, DoubleComplex> && std::same_as<coefficient_t<B>, DoubleComplex>;

// Opt-in element-wise fast quotient without range check (branch-free, vectorisable, inlined). Only for divisors that
// are non-zero and of normal size, e.g. voltages: inf/NaN otherwise.
template <class A, class B>
    requires array_operands<A, B> && complex_operands<A, B>
constexpr auto divide_unchecked(A const& a, B const& b) {
    return transform(a, b, [](DoubleComplex const& x, DoubleComplex const& y) { return divide_unchecked(x, y); });
}
// Complex: the fast quotient of all coefficients and one range check for the whole array; if that fails (rare), and
// for real operands, the scalar divide per coefficient (complex: std::complex division where the fast one is not
// finite).
template <class A, class B>
    requires array_operands<A, B>
constexpr auto operator/(A const& a, B const& b) {
    if constexpr (complex_operands<A, B>) {
        auto const result = divide_unchecked(a, b);
        if (all_finite(result)) [[likely]] {
            return result;
        }
    }
    return transform(a, b, divides{});
}
template <class A, class B>
    requires array_operands<A, B>
constexpr auto operator==(A const& a, B const& b) {
    return transform(a, b, std::equal_to{});
}
template <class A, class B>
    requires array_operands<A, B>
constexpr auto operator<(A const& a, B const& b) {
    return transform(a, b, std::less{});
}
template <class A, class B>
    requires array_operands<A, B>
constexpr auto operator>(A const& a, B const& b) {
    return transform(a, b, std::greater{});
}
template <class A, class B>
    requires array_operands<A, B>
constexpr auto operator<=(A const& a, B const& b) {
    return transform(a, b, std::less_equal{});
}
template <class A, class B>
    requires array_operands<A, B>
constexpr auto operator>=(A const& a, B const& b) {
    return transform(a, b, std::greater_equal{});
}
template <custom_array A> constexpr auto operator-(A const& a) { return transform(a, std::negate{}); }

template <custom_array A> constexpr auto real(A const& a) { return a.real(); }
template <custom_array A> constexpr auto imag(A const& a) { return a.imag(); }
template <custom_array A> constexpr auto conj(A const& a) {
    return transform(a, [](auto const& x) {
        if constexpr (std::same_as<typename A::Scalar, DoubleComplex>) {
            return std::conj(x);
        } else {
            return x;
        }
    });
}
template <custom_array A> constexpr auto abs(A const& a) {
    return transform(a, [](auto const& x) { return std::abs(x); });
}
template <custom_array A> constexpr auto abs2(A const& a) {
    return transform(a, [](auto const& x) {
        if constexpr (std::same_as<typename A::Scalar, DoubleComplex>) {
            return std::norm(x);
        } else {
            return x * x;
        }
    });
}
template <custom_array A> constexpr auto sqrt(A const& a) {
    return transform(a, [](auto const& x) { return std::sqrt(x); });
}
template <custom_array A> constexpr auto exp(A const& a) {
    return transform(a, [](auto const& x) { return std::exp(x); });
}
template <custom_array A> constexpr auto cos(A const& a) {
    return transform(a, [](auto const& x) { return std::cos(x); });
}
template <custom_array A> constexpr auto sin(A const& a) {
    return transform(a, [](auto const& x) { return std::sin(x); });
}
template <custom_array A> constexpr auto arg(A const& a) {
    return transform(a, [](auto const& x) { return std::arg(x); });
}

// Fused block products: result += lhs * rhs or result -= lhs * rhs, without a temporary product array.
// Per result column, the products are summed in local doubles (complex: real and imaginary parts interleaved), so they
// stay in packed registers. result must not overlap lhs or rhs.
namespace detail {
template <bool subtract, class Result, class LHS, class RHS>
constexpr void update_product(Result& result, LHS const& lhs, RHS const& rhs) {
    using T = Result::Scalar;
    static_assert(std::same_as<T, typename LHS::Scalar> && std::same_as<T, typename RHS::Scalar>);
    static_assert(Result::RowsAtCompileTime == LHS::RowsAtCompileTime &&
                  Result::ColsAtCompileTime == RHS::ColsAtCompileTime &&
                  LHS::ColsAtCompileTime == RHS::RowsAtCompileTime);
    constexpr Idx rows = Result::RowsAtCompileTime;
    constexpr bool is_complex = std::same_as<T, DoubleComplex>;
    constexpr Idx width = is_complex ? 2 : 1;

    // the rows are unrolled at compile time, so that the sums stay in registers also without loop unrolling (-O2)
    for (Idx const c : IdxRange{Result::ColsAtCompileTime}) {
        // set by the first product (k = 0), not zero-initialised
        std::array<double, static_cast<std::size_t>(width * rows)>
            sum; // NOLINT(cppcoreguidelines-pro-type-member-init)
        // first product sets the sum, the others add to it (peeled: no per-coefficient select)
        auto const accumulate = [&lhs, &rhs, &sum, c]<bool first>(Idx k) {
            if constexpr (is_complex) {
                double const b_real = rhs(k, c).real();
                double const b_imag = rhs(k, c).imag();
                unrolled_for<rows>([&lhs, &sum, k, b_real, b_imag]<Idx r> {
                    double const a_real = lhs(r, k).real();
                    double const a_imag = lhs(r, k).imag();
                    double const real = (a_real * b_real) - (a_imag * b_imag);
                    double const imag = (a_real * b_imag) + (a_imag * b_real);
                    std::get<2 * r>(sum) = first ? real : std::get<2 * r>(sum) + real;
                    std::get<(2 * r) + 1>(sum) = first ? imag : std::get<(2 * r) + 1>(sum) + imag;
                });
            } else {
                double const b = rhs(k, c);
                unrolled_for<rows>([&lhs, &sum, k, b]<Idx r> {
                    double const product = lhs(r, k) * b;
                    std::get<r>(sum) = first ? product : std::get<r>(sum) + product;
                });
            }
        };
        accumulate.template operator()<true>(0);
        for (Idx const k : IdxRange{1, LHS::ColsAtCompileTime}) {
            accumulate.template operator()<false>(k);
        }
        unrolled_for<rows>([&result, &sum, c]<Idx r> {
            T value{};
            if constexpr (is_complex) {
                value = T{std::get<2 * r>(sum), std::get<(2 * r) + 1>(sum)};
            } else {
                value = std::get<r>(sum);
            }
            if constexpr (subtract) {
                result(r, c) -= value;
            } else {
                result(r, c) += value;
            }
        });
    }
}
} // namespace detail

// result += lhs * rhs (matrix product)
template <class Result, custom_array LHS, custom_array RHS>
    requires custom_array<std::remove_cvref_t<Result>>
// NOLINTNEXTLINE(cppcoreguidelines-missing-std-forward): written through, also for view temporaries
constexpr void add_product(Result&& result, LHS const& lhs, RHS const& rhs) {
    detail::update_product<false>(result, lhs, rhs);
}
// result -= lhs * rhs (matrix product)
template <class Result, custom_array LHS, custom_array RHS>
    requires custom_array<std::remove_cvref_t<Result>>
// NOLINTNEXTLINE(cppcoreguidelines-missing-std-forward): written through, also for view temporaries
constexpr void subtract_product(Result&& result, LHS const& lhs, RHS const& rhs) {
    detail::update_product<true>(result, lhs, rhs);
}

} // namespace power_grid_model::three_phase_tensor
