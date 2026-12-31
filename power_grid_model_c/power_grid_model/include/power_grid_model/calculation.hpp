// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "calculation_parameters.hpp"
#include "common/common.hpp"
#include "common/enum.hpp"
#include "common/exception.hpp"
#include "common/logging.hpp"
#include "main_core/calculation_input_preparation.hpp"
#include "main_core/warm_start.hpp"
#include "main_model_fwd.hpp"
#include "math_solver/math_solver_dispatch.hpp"
#include "math_solver/y_bus.hpp"

#include <concepts>

namespace power_grid_model {

struct calculation_type_t {};
struct power_flow_t : calculation_type_t {};
struct state_estimation_t : calculation_type_t {};
struct short_circuit_t : calculation_type_t {};

template <typename T>
concept calculation_type_tag = std::derived_from<T, calculation_type_t>;

template <class... Args>
decltype(auto) inline calculation_symmetry_func_selector(CalculationSymmetry calculation_symmetry, functor_c auto f,
                                                         Args&&... args) {
    using enum CalculationSymmetry;

    switch (calculation_symmetry) {
    case symmetric:
        return f.template operator()<symmetric_t>(std::forward<Args>(args)...);
    case asymmetric:
        return f.template operator()<asymmetric_t>(std::forward<Args>(args)...);
    default:
        throw BadInternalEnumValueError{"Calculation symmetry selector", calculation_symmetry};
    }
}

template <class... Args>
decltype(auto) inline calculation_type_func_selector(CalculationType calculation_type, functor_c auto f,
                                                     Args&&... args) {
    using enum CalculationType;

    switch (calculation_type) {
    case CalculationType::power_flow:
        return f.template operator()<power_flow_t>(std::forward<Args>(args)...);
    case CalculationType::state_estimation:
        return f.template operator()<state_estimation_t>(std::forward<Args>(args)...);
    case CalculationType::short_circuit:
        return f.template operator()<short_circuit_t>(std::forward<Args>(args)...);
    default:
        throw BadInternalEnumValueError{"CalculationType", calculation_type};
    }
}

template <class... Args>
decltype(auto) inline calculation_type_symmetry_func_selector(CalculationType calculation_type,
                                                              CalculationSymmetry calculation_symmetry,
                                                              functor_c auto f, Args&&... args) {
    calculation_type_func_selector(
        calculation_type,
        []<calculation_type_tag calculation_type, typename... Args_>(CalculationSymmetry calculation_symmetry_,
                                                                     functor_c auto f_, Args_&&... args_) {
            calculation_symmetry_func_selector(
                calculation_symmetry_,
                []<symmetry_tag sym, typename... SubArgs>(functor_c auto sub_f, SubArgs&&... sub_args) {
                    sub_f.template operator()<calculation_type, sym>(std::forward<SubArgs>(sub_args)...);
                },
                f_, std::forward<Args_>(args_)...);
        },
        calculation_symmetry, f, std::forward<Args>(args)...);
}

template <typename T, typename sym> struct Calculator;

template <symmetry_tag sym> struct Calculator<power_flow_t, sym> {
    template <typename State>
    static auto preparer(State const& state, ComponentToMathCoupling& /*comp_coup*/, MainModelOptions const& options,
                         PowerFlowWarmStart const* warm_start = nullptr) {
        return [&state, initialization = options.calculation_initialization, warm_start](Idx n_math_solvers) {
            auto input = main_core::prepare_power_flow_input<sym>(state, n_math_solvers, warm_start);
            for (auto& math_input : input) {
                math_input.initialization = initialization;
            }
            return input;
        };
    }
    static auto solver(CalculationMethod calculation_method, MainModelOptions const& options, bool cache_run,
                       Logger& logger) {
        return [calculation_method, err_tol = options.err_tol, max_iter = options.max_iter, &logger,
                cache_run](MathSolverProxy<sym>& solver, YBus<sym> const& y_bus, PowerFlowInput<sym> const& input,
                           bool capture_jacobian_state, bool capture_nodal_state) {
            return solver.get().run_power_flow(input, err_tol, max_iter, cache_run, logger, calculation_method, y_bus,
                                               capture_jacobian_state, capture_nodal_state);
        };
    }
};
template <symmetry_tag sym> struct Calculator<state_estimation_t, sym> {
    template <typename State>
    static auto preparer(State const& state, ComponentToMathCoupling& /*comp_coup*/,
                         MainModelOptions const& /*options*/) {
        return [&state](Idx n_math_solvers) {
            return main_core::prepare_state_estimation_input<sym>(state, n_math_solvers);
        };
    }
    static auto solver(CalculationMethod calculation_method, MainModelOptions const& options, bool /*cache_run*/,
                       Logger& logger) {
        return [calculation_method, err_tol = options.err_tol, max_iter = options.max_iter,
                &logger](MathSolverProxy<sym>& solver, YBus<sym> const& y_bus, StateEstimationInput<sym> const& input,
                         bool /*capture_jacobian_state*/, bool /*capture_nodal_state*/) {
            return solver.get().run_state_estimation(input, err_tol, max_iter, logger, calculation_method, y_bus);
        };
    }
};

template <symmetry_tag sym> struct Calculator<short_circuit_t, sym> {
    template <typename State>
    static auto preparer(State const& state, ComponentToMathCoupling& comp_coup, MainModelOptions const& options) {
        return [&state, &comp_coup, voltage_scaling = options.short_circuit_voltage_scaling](Idx n_math_solvers) {
            return main_core::prepare_short_circuit_input<sym>(state, comp_coup, n_math_solvers, voltage_scaling);
        };
    }
    static auto solver(CalculationMethod calculation_method, MainModelOptions const& /*options*/, bool /*cache_run*/,
                       Logger& logger) {
        return [calculation_method, &logger](MathSolverProxy<sym>& solver, YBus<sym> const& y_bus,
                                             ShortCircuitInput const& input, bool /*capture_jacobian_state*/,
                                             bool /*capture_nodal_state*/) {
            return solver.get().run_short_circuit(input, logger, calculation_method, y_bus);
        };
    }
};

} // namespace power_grid_model
