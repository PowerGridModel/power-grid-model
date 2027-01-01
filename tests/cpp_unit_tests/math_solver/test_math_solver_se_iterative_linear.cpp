// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include "test_math_solver_se.hpp" // NOLINT(misc-include-cleaner)

#include <power_grid_model/math_solver/iterative_linear_se_solver.hpp> // NOLINT(misc-include-cleaner)

#include <power_grid_model/common/common.hpp>

#include <doctest/doctest.h>

TYPE_TO_STRING_AS("IterativeLinearSESolver<symmetric_t>",
                  power_grid_model::math_solver::IterativeLinearSESolver<power_grid_model::symmetric_t>);
TYPE_TO_STRING_AS("IterativeLinearSESolver<asymmetric_t>",
                  power_grid_model::math_solver::IterativeLinearSESolver<power_grid_model::asymmetric_t>);

namespace power_grid_model::math_solver {
TEST_CASE_TEMPLATE_INVOKE(test_math_solver_se_id, IterativeLinearSESolver<symmetric_t>);
TEST_CASE_TEMPLATE_INVOKE(test_math_solver_se_id, IterativeLinearSESolver<asymmetric_t>);
TEST_CASE_TEMPLATE_INVOKE(test_math_solver_se_zero_variance_id, IterativeLinearSESolver<symmetric_t>);
TEST_CASE_TEMPLATE_INVOKE(test_math_solver_se_measurements_id, IterativeLinearSESolver<symmetric_t>);

TEST_CASE("IterativeLinearSESolver converges quickly on stiff magnitude-only feeder") {
    constexpr Idx n_bus = 12;
    MathModelTopology topo;
    topo.slack_bus = 0;
    topo.phase_shift.assign(n_bus, 0.0);
    topo.sources_per_bus = {from_sparse, {0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}};
    topo.shunts_per_bus = {from_sparse, std::vector<Idx>(n_bus + 1, 0)};
    topo.load_gens_per_bus = {from_sparse, {0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}};
    topo.voltage_sensors_per_bus = {from_sparse, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12}};
    topo.power_sensors_per_bus = {from_sparse, std::vector<Idx>(n_bus + 1, 0)};
    topo.power_sensors_per_source = {from_sparse, {0, 1}};
    topo.power_sensors_per_load_gen = {from_sparse, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}};
    topo.power_sensors_per_shunt = {from_sparse, {0}};
    topo.power_sensors_per_branch_from = {from_sparse, std::vector<Idx>(n_bus + 1, 0)};
    topo.power_sensors_per_branch_to = {from_sparse, std::vector<Idx>(n_bus + 1, 0)};
    topo.current_sensors_per_branch_from = {from_sparse, std::vector<Idx>(n_bus + 1, 0)};
    topo.current_sensors_per_branch_to = {from_sparse, std::vector<Idx>(n_bus + 1, 0)};
    for (Idx i = 0; i < n_bus - 1; ++i) {
        topo.branch_bus_idx.push_back({i, i + 1});
    }

    MathModelParam<symmetric_t> param;
    param.source_param = {{.y1 = 100.0 - 500.0i, .y0 = 100.0 - 500.0i}};
    // Realistic HV per-unit line admittance (rho ~ 0.974; plain Picard takes ~524 iterations).
    DoubleComplex const y_line = 1.0 / DoubleComplex{0.0005, 0.003};
    param.branch_param.assign(n_bus - 1, BranchCalcParam<symmetric_t>{.value = {y_line, -y_line, -y_line, y_line}});

    YBus<symmetric_t> const y_bus{topo, std::move(param)};
    std::vector<DoubleComplex> u_ref(n_bus);
    for (Idx i = 0; i < n_bus; ++i) {
        double const mag = 1.0 - 0.005 * static_cast<double>(i);
        double const ang = -0.04 * static_cast<double>(i);
        u_ref[i] = std::polar(mag, ang);
    }

    // Compute exact nodal injections S = U * conj(Y * U)
    std::vector<DoubleComplex> i_ref(n_bus, 0.0);
    for (Idx b = 0; b < n_bus - 1; ++b) {
        Idx const f = b;
        Idx const t = b + 1;
        DoubleComplex const i_ft = y_line * (u_ref[f] - u_ref[t]);
        i_ref[f] += i_ft;
        i_ref[t] -= i_ft;
    }

    StateEstimationInput<symmetric_t> input;
    input.source_status = {1};
    input.load_gen_status.assign(n_bus - 1, 1);
    input.measured_voltage.resize(n_bus);
    for (Idx i = 0; i < n_bus; ++i) {
        // Magnitude-only voltage sensors with very small variance relative to power sensors (ratio 1e4).
        input.measured_voltage[i] = {.value = DoubleComplex{std::abs(u_ref[i]), nan}, .variance = 1.0e-10};
    }
    input.measured_source_power.resize(1);
    DoubleComplex const s0 = u_ref[0] * std::conj(i_ref[0]);
    input.measured_source_power[0] = {.real_component = {.value = s0.real(), .variance = 1.0e-6},
                                      .imag_component = {.value = s0.imag(), .variance = 1.0e-6}};
    input.measured_load_gen_power.resize(n_bus - 1);
    for (Idx i = 1; i < n_bus; ++i) {
        DoubleComplex const si = u_ref[i] * std::conj(i_ref[i]);
        input.measured_load_gen_power[i - 1] = {.real_component = {.value = si.real(), .variance = 1.0e-6},
                                                .imag_component = {.value = si.imag(), .variance = 1.0e-6}};
    }

    IterativeLinearSESolver<symmetric_t> solver{y_bus, topo};
    common::logging::NoLogger log;
    auto const output = solver.run_state_estimation(y_bus, input, 1.0e-8, 20, log);
    for (Idx i = 0; i < n_bus; ++i) {
        CHECK(cabs(output.u[i] - u_ref[i]) < 1.0e-6);
    }
}
} // namespace power_grid_model::math_solver
