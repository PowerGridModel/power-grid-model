// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "common.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <complex>
#include <concepts>
#include <functional>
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

// Coefficient product used by the tensor kernels (element-wise *, dot, diag_mult, outer product, inverse).
//
// For two complex numbers: the textbook (a + bi)(c + di) = (ac - bd) + (ad + bc)i, as in Eigen's vectorized kernels
// (used for these tensors before) and MSVC's std::complex. With GCC and Clang, std::complex operator* (libstdc++ and
// libc++) copies the left operand and applies *= to the underlying _Complex value, which is a C99 Annex G product:
// the textbook formula plus a NaN check and a __muldc3 call that recovers infinities. Clang expands all of this before
// inlining, so a 3x3 tensor-vector dot was "too costly to inline" and every tensor kernel in the sparse LU loops became
// an out-of-line call. Infinity recovery is not needed here.
// Where FMA is available (e.g. arm64), the compiler may contract ac - bd into a fused multiply-add (< 1 ulp change).
constexpr DoubleComplex multiply(DoubleComplex const& x, DoubleComplex const& y) {
    return {(x.real() * y.real()) - (x.imag() * y.imag()), (x.real() * y.imag()) + (x.imag() * y.real())};
}
template <class A, class B> constexpr auto multiply(A const& a, B const& b) { return a * b; }
struct multiplies {
    template <class A, class B> constexpr auto operator()(A const& a, B const& b) const { return multiply(a, b); }
};

// Coefficient quotient used by element-wise / on tensors.
//
// For two complex numbers, std::complex operator/ is an out-of-line __divdc3 call with GCC and Clang (C99 Annex G).
// Like Eigen's vectorized kernels (used for these tensors before), scale the divisor by s = max(|c|, |d|) so that
// |c + di|^2 can neither overflow nor underflow. Two reciprocals (of s and of the scaled denominator) replace the six
// divisions of Eigen's formula; the result can differ from Eigen's and from std::complex in the last bits.
//
// Range: 1 / s overflows for s below about 5.6e-308 (1 / DBL_MAX), giving NaN where std::complex is finite, and
// loses a few bits for s above about 4.5e307. That is far outside any physical value (Eigen's vectorized kernel
// already underflowed below about 1e-154), so the reciprocals are kept: dividing by s instead is ~40-60% slower.
// A zero divisor gives NaN, like Eigen's vectorized kernel (std::complex gives inf).
constexpr DoubleComplex divide(DoubleComplex const& x, DoubleComplex const& y) {
    double const inv_scale = 1.0 / std::max(std::abs(y.real()), std::abs(y.imag()));
    double const c = y.real() * inv_scale;
    double const d = y.imag() * inv_scale;
    double const factor = inv_scale / ((c * c) + (d * d));
    return {((x.real() * c) + (x.imag() * d)) * factor, ((x.imag() * c) - (x.real() * d)) * factor};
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
template <class T, int Rows, int Cols, int Stride> class ArrayView;

// Owning arrays have their own storage: they never partially overlap another array.
template <class A> constexpr bool is_owning_array_v = false;
template <class T, int Rows, int Cols> constexpr bool is_owning_array_v<Array<T, Rows, Cols>> = true;

// The result is initialised in one go from the unrolled coefficients, so the compiler can keep them in registers
// instead of storing them one by one into a temporary and copying that. They are computed directly in the member
// initialiser of the result: building them in a lambda into a std::array first made MSVC stop inlining small kernels
// such as cabs() into their callers.
template <array_like A, class F> constexpr auto transform(A const& a, F f) {
    using T = std::remove_cvref_t<decltype(f(a(0, 0)))>;
    return Array<T, A::RowsAtCompileTime, A::ColsAtCompileTime>{transform_tag, a, f};
}

template <class A> constexpr decltype(auto) coefficient(A const& a, int r, int c) {
    if constexpr (array_like<A>) {
        return a(r, c);
    } else {
        return a;
    }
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
    for (int c = 0; c != Shape::ColsAtCompileTime; ++c) {
        for (int r = 0; r != Shape::RowsAtCompileTime; ++r) {
            result(r, c) = f(coefficient(a, r, c), coefficient(b, r, c));
        }
    }
    return result;
}

template <class Derived, class T, int Rows, int Cols> class ArrayOperations {
  public:
    using Scalar = T;
    using custom_array_tag = void;
    static constexpr int RowsAtCompileTime = Rows;
    static constexpr int ColsAtCompileTime = Cols;
    static constexpr int Options = 0; // Column-major Eigen interoperability.

    static constexpr int size() { return Rows * Cols; }
    constexpr T& operator()(Idx r, Idx c) {
        assert(r >= 0 && r < Rows && c >= 0 && c < Cols);
        return derived().coefficient(r, c);
    }
    constexpr T const& operator()(Idx r, Idx c) const {
        assert(r >= 0 && r < Rows && c >= 0 && c < Cols);
        return derived().coefficient(r, c);
    }
    constexpr T& operator()(Idx i) { return (*this)(i % Rows, i / Rows); }
    constexpr T const& operator()(Idx i) const { return (*this)(i % Rows, i / Rows); }
    constexpr T& operator[](Idx i) { return (*this)(i); }
    constexpr T const& operator[](Idx i) const { return (*this)(i); }

    template <class A> constexpr Derived& assign(A const& value) {
        // Same shape only: Array{value} would otherwise turn a vector into a diagonal tensor (Eigen rejects it too).
        static_assert(A::RowsAtCompileTime == Rows && A::ColsAtCompileTime == Cols, "assignment of a different shape");
        // Evaluate before writing, including overlapping strided views.
        Array<T, Rows, Cols> const copy{value};
        for (int i = 0; i != size(); ++i) {
            (*this)(i) = copy(i);
        }
        return derived();
    }
    // Compound assignment. A scalar (copied first) or an owning array cannot partially overlap this array, so it is
    // applied in place, element by element, without the temporaries of assign(). Views may overlap and take the safe
    // path.
    template <class A, class F> constexpr Derived& update(A const& value, F f) {
        if constexpr (!array_like<A>) {
            A const scalar = value; // a copy: the scalar may be a coefficient of this array, as in v /= v(0)
            for (int c = 0; c != Cols; ++c) {
                for (int r = 0; r != Rows; ++r) {
                    (*this)(r, c) = f((*this)(r, c), scalar);
                }
            }
            return derived();
        } else if constexpr (is_owning_array_v<A>) {
            for (int c = 0; c != Cols; ++c) {
                for (int r = 0; r != Rows; ++r) {
                    (*this)(r, c) = f((*this)(r, c), value(r, c));
                }
            }
            return derived();
        } else {
            return assign(transform(derived(), value, f));
        }
    }
    template <class A> constexpr Derived& operator+=(A const& value) { return update(value, std::plus{}); }
    template <class A> constexpr Derived& operator-=(A const& value) { return update(value, std::minus{}); }
    template <class A> constexpr Derived& operator*=(A const& value) { return update(value, multiplies{}); }
    template <class A> constexpr Derived& operator/=(A const& value) { return update(value, divides{}); }

    constexpr void setConstant(T const& value) {
        for (int i = 0; i != size(); ++i) {
            (*this)(i) = value;
        }
    }
    constexpr void setZero() { setConstant(T{}); }
    constexpr auto real() const {
        return transform(derived(), [](auto const& x) { return std::real(x); });
    }
    constexpr auto imag() const {
        return transform(derived(), [](auto const& x) { return std::imag(x); });
    }
    constexpr auto isNaN() const {
        return transform(derived(), [](auto const& x) { return std::isnan(std::real(x)) || std::isnan(std::imag(x)); });
    }
    constexpr bool all() const {
        for (int i = 0; i != size(); ++i) {
            if (!static_cast<bool>((*this)(i))) {
                return false;
            }
        }
        return true;
    }
    constexpr bool any() const {
        for (int i = 0; i != size(); ++i) {
            if (static_cast<bool>((*this)(i))) {
                return true;
            }
        }
        return false;
    }
    constexpr T sum() const {
        T result = (*this)(0);
        for (int i = 1; i != size(); ++i) {
            result += (*this)(i);
        }
        return result;
    }
    constexpr T mean() const { return sum() / T{static_cast<double>(size())}; }
    constexpr T maxCoeff() const {
        T result = (*this)(0);
        for (int i = 1; i != size(); ++i) {
            result = std::max(result, (*this)(i));
        }
        return result;
    }
    template <array_like A> constexpr bool isApprox(A const& other, double precision = 1e-12) const {
        static_assert(A::RowsAtCompileTime == Rows && A::ColsAtCompileTime == Cols);
        double difference{};
        double left_norm{};
        double right_norm{};
        for (int c = 0; c != Cols; ++c) {
            for (int r = 0; r != Rows; ++r) {
                difference += std::norm((*this)(r, c) - other(r, c));
                left_norm += std::norm((*this)(r, c));
                right_norm += std::norm(other(r, c));
            }
        }
        return difference <= precision * precision * std::min(left_norm, right_norm);
    }

    class CommaInitializer {
      public:
        constexpr CommaInitializer(ArrayOperations& target, T const& first) : target_{target} { put(first); }
        constexpr ~CommaInitializer() { assert(next_ == size()); }
        constexpr CommaInitializer& operator,(T const& value) {
            put(value);
            return *this;
        }

      private:
        constexpr void put(T const& value) {
            assert(next_ < size());
            target_(next_ / Cols, next_ % Cols) = value;
            ++next_;
        }
        ArrayOperations& target_;
        int next_{};
    };
    constexpr auto operator<<(T const& first) { return CommaInitializer{*this, first}; }

  private:
    constexpr Derived& derived() { return static_cast<Derived&>(*this); }
    constexpr Derived const& derived() const { return static_cast<Derived const&>(*this); }
};

template <class T, int Rows, int Cols> class Array : public ArrayOperations<Array<T, Rows, Cols>, T, Rows, Cols> {
  public:
    constexpr Array() = default;
    static constexpr Array Zero() { return {}; }
    // f applied to every coefficient of a, in storage (column-major) order; used by transform()
    template <array_like A, class F>
        requires(A::RowsAtCompileTime == Rows && A::ColsAtCompileTime == Cols)
    constexpr Array(transform_t /* tag */, A const& a, F const& f)
        : Array{transform_tag, a, f, std::make_index_sequence<Rows * Cols>{}} {}
    // a complex 3-phase vector from one value: the symmetric phasor (value, value * a^2, value * a)
    explicit constexpr Array(T const& value)
        requires(Rows == 3 && Cols == 1 && std::same_as<T, DoubleComplex>)
        : values_{value, value * a2, value * a} {}
    explicit constexpr Array(T const& value)
        requires(!(Rows == 3 && Cols == 1 && std::same_as<T, DoubleComplex>))
    {
        if constexpr (Cols == 1) {
            this->setConstant(value);
        } else {
            for (int i = 0; i != Rows; ++i) {
                (*this)(i, i) = value;
            }
        }
    }
    explicit constexpr Array(std::piecewise_construct_t, T const& value) { this->setConstant(value); }
    constexpr Array(T const& x, T const& y, T const& z)
        requires(Rows == 3 && Cols == 1)
        : values_{x, y, z} {}
    explicit constexpr Array(T const& self, T const& mutual)
        requires(Rows == Cols)
    {
        this->setConstant(mutual);
        for (int i = 0; i != Rows; ++i) {
            (*this)(i, i) = self;
        }
    }
    template <int C = Cols>
        requires(Rows == C && C > 1)
    explicit constexpr Array(Array<T, Rows, 1> const& diagonal) {
        for (int i = 0; i != Rows; ++i) {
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
        for (int c = 0; c != Cols; ++c) {
            for (int r = 0; r != Rows; ++r) {
                (*this)(r, c) = other(r, c);
            }
        }
    }
    template <array_like A>
        requires(A::RowsAtCompileTime == Rows && A::ColsAtCompileTime == Cols)
    constexpr Array& operator=(A const& other) {
        return this->assign(other);
    }
    constexpr T& coefficient(Idx r, Idx c) { return values_[c * Rows + r]; }
    constexpr T const& coefficient(Idx r, Idx c) const { return values_[c * Rows + r]; }
    constexpr T* data() { return values_.data(); }
    constexpr T const* data() const { return values_.data(); }
    constexpr auto col(Idx c) & {
        assert(c >= 0 && c < Cols);
        return ArrayView<T, Rows, 1, Rows>{values_.data() + c * Rows};
    }

  private:
    template <array_like A, class F, std::size_t... i>
    constexpr Array(transform_t /* tag */, A const& a, F const& f, std::index_sequence<i...> /* indices */)
        : values_{f(a(int(i % Rows), int(i / Rows)))...} {}

    std::array<T, Rows * Cols> values_{};
};

template <class T, int Rows, int Cols, int Stride>
class ArrayView : public ArrayOperations<ArrayView<T, Rows, Cols, Stride>, T, Rows, Cols> {
  public:
    explicit constexpr ArrayView(T* data) : data_{data} {}
    constexpr ArrayView(ArrayView const&) = default;
    constexpr ArrayView& operator=(ArrayView const& other) { return this->assign(other); }
    template <array_like A>
        requires(A::RowsAtCompileTime == Rows && A::ColsAtCompileTime == Cols)
    constexpr ArrayView& operator=(A const& other) {
        return this->assign(other);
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
    requires array_operands<A, B>
constexpr auto operator/(A const& a, B const& b) {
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

} // namespace power_grid_model::three_phase_tensor
