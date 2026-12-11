// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "three_phase_tensor.hpp"

#include <Eigen/Core>
#include <Eigen/Dense>

#include <type_traits>

namespace power_grid_model {

using Eigen::arg;
using Eigen::conj;
using Eigen::imag;
using Eigen::real;

template <column_vector_or_tensor A> inline auto cabs(Eigen::ArrayBase<A> const& value) {
    if constexpr (std::same_as<typename A::Scalar, DoubleComplex>) {
        return sqrt(abs2(value));
    } else {
        return value.abs();
    }
}

namespace detail {
template <column_vector_or_tensor A> inline auto const& dot_prepare(Eigen::MatrixBase<A> const& value) { return value; }
template <column_vector_or_tensor A> inline auto dot_prepare(Eigen::ArrayBase<A> const& value) {
    return value.matrix();
}
} // namespace detail

template <column_vector_or_tensor... A>
    requires(!(three_phase_tensor::custom_array<A> || ...))
inline auto dot(A const&... values) {
    return (... * detail::dot_prepare(values)).array();
}

template <column_vector A> inline auto max_val(Eigen::ArrayBase<A> const& value) { return value.maxCoeff(); }
template <rk2_tensor A> inline auto sum_row(Eigen::ArrayBase<A> const& value) { return value.rowwise().sum(); }
template <column_vector A> inline auto sum_val(Eigen::ArrayBase<A> const& value) { return value.sum(); }
template <column_vector A> inline auto mean_val(Eigen::ArrayBase<A> const& value) { return value.mean(); }
template <class A> inline bool is_nan(Eigen::ArrayBase<A> const& value) { return value.isNaN().all(); }
template <class A> inline bool is_normal(Eigen::ArrayBase<A> const& value) {
    return is_normal(value(0)) && is_normal(value(1)) && is_normal(value(2));
}
template <rk2_tensor A> inline auto hermitian_transpose(Eigen::ArrayBase<A> const& value) {
    return value.matrix().adjoint().array();
}
template <rk2_tensor A, column_vector B> inline void add_diag(Eigen::ArrayBase<A>& x, Eigen::ArrayBase<B> const& y) {
    x.matrix().diagonal() += y.matrix();
}

template <class A>
    requires(three_phase_tensor::array_like<std::remove_const_t<A>> &&
             (!three_phase_tensor::custom_array<std::remove_const_t<A>> || requires(A& value) { value.data(); }))
decltype(auto) eigen_matrix(A& value) {
    if constexpr (three_phase_tensor::custom_array<std::remove_const_t<A>>) {
        using Matrix = Eigen::Matrix<typename A::Scalar, A::RowsAtCompileTime, A::ColsAtCompileTime, Eigen::ColMajor>;
        using Mapped = std::conditional_t<std::is_const_v<A>, Matrix const, Matrix>;
        return Eigen::Map<Mapped, Eigen::Unaligned>{value.data()};
    } else {
        return value.matrix();
    }
}

template <class A, class Derived> void assign_eigen(A& target, Eigen::ArrayBase<Derived> const& expression) {
    if constexpr (three_phase_tensor::custom_array<A>) {
        // Evaluate once: coefficient-wise access can repeatedly evaluate an Eigen product.
        eigen_matrix(target) = expression.matrix().eval();
    } else {
        // An Eigen target (e.g. the symmetric blocks of the iterative linear SE) handles aliasing itself, also
        // in place for permutation products: no temporary.
        target = expression;
    }
}

} // namespace power_grid_model
