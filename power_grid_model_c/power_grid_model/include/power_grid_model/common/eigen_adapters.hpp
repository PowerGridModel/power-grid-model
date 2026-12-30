// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "three_phase_tensor.hpp"

#include <Eigen/Core>
#include <Eigen/Dense>

#include <type_traits>

namespace power_grid_model {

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
template <rk2_tensor A> inline auto hermitian_transpose(Eigen::ArrayBase<A> const& value) {
    return value.matrix().adjoint().array();
}

// custom array with contiguous storage: Eigen::Map over it (read-only if A is const)
template <class A>
    requires three_phase_tensor::custom_array<std::remove_const_t<A>> && requires(A& value) { value.data(); }
auto eigen_matrix(A& value) {
    using Matrix = Eigen::Matrix<typename A::Scalar, A::RowsAtCompileTime, A::ColsAtCompileTime, Eigen::ColMajor>;
    using Mapped = std::conditional_t<std::is_const_v<A>, Matrix const, Matrix>;
    return Eigen::Map<Mapped, Eigen::Unaligned>{value.data()};
}

// Eigen array: its matrix view
template <class A>
    requires three_phase_tensor::array_like<std::remove_const_t<A>> &&
             (!three_phase_tensor::custom_array<std::remove_const_t<A>>)
decltype(auto) eigen_matrix(A& value) {
    return value.matrix();
}

template <class A, class Derived> void assign_eigen(A& target, Eigen::ArrayBase<Derived> const& expression) {
    if constexpr (three_phase_tensor::custom_array<A>) {
        eigen_matrix(target) = expression.matrix().eval(); // evaluate once
    } else {
        target = expression; // Eigen handles aliasing (also in-place permutations)
    }
}

} // namespace power_grid_model
