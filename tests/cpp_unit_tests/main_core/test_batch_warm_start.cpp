// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include <power_grid_model/auxiliary/dataset.hpp>
#include <power_grid_model/auxiliary/input.hpp>
#include <power_grid_model/auxiliary/meta_data_gen.hpp>
#include <power_grid_model/auxiliary/update.hpp>
#include <power_grid_model/calculation_state.hpp>
#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/enum.hpp>
#include <power_grid_model/common/exception.hpp>
#include <power_grid_model/main_model.hpp>
#include <power_grid_model/main_model_fwd.hpp>
#include <power_grid_model/math_solver/math_solver.hpp>
#include <power_grid_model/math_solver/math_solver_dispatch.hpp>

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace power_grid_model {
namespace {
constexpr Idx n_warm_start_scenarios = 2;
constexpr ID load_id = 4;

MainModel make_warm_start_test_model(MathSolverDispatcher const& dispatcher, bool include_initial_voltage = true) {
    NodeInput const node_without_start{.id = 1, .u_rated = 10.0e3};
    NodeInput const node_with_start{.id = 1, .u_rated = 10.0e3, .u_pu = 0.7, .u_angle = 0.0};
    std::array<NodeInput, 2> const nodes{{{.id = 0, .u_rated = 10.0e3},
                                          include_initial_voltage ? node_with_start : node_without_start}};
    SourceInput const source{.id = 2,
                             .node = 0,
                             .status = 1,
                             .u_ref = 1.0,
                             .u_ref_angle = 0.0,
                             .sk = 10.0e6,
                             .rx_ratio = 0.1,
                             .z01_ratio = 3.0};
    LineInput const line{.id = 3,
                         .from_node = 0,
                         .to_node = 1,
                         .from_status = 1,
                         .to_status = 1,
                         .r1 = 3.0,
                         .x1 = 4.0,
                         .c1 = 0.0,
                         .tan1 = 0.0,
                         .r0 = 3.0,
                         .x0 = 4.0,
                         .c0 = 0.0,
                         .tan0 = 0.0,
                         .i_n = 1000.0};
    SymLoadGenInput const load{.id = load_id,
                               .node = 1,
                               .status = 1,
                               .type = LoadGenType::const_pq,
                               .p_specified = 5.0e5,
                               .q_specified = 2.0e5};

    auto const& metadata = meta_data::meta_data_gen::meta_data;
    ConstDataset input{false, 1, "input", metadata};
    input.add_buffer("node", 2, 2, nullptr, nodes.data());
    input.add_buffer("source", 1, 1, nullptr, &source);
    input.add_buffer("line", 1, 1, nullptr, &line);
    input.add_buffer("sym_load", 1, 1, nullptr, &load);

    return MainModel{50.0, input, dispatcher};
}

std::vector<std::optional<ModelStateOutput>> calculate_batch(BatchInitialization initialization) {
    MathSolverDispatcher const dispatcher{math_solver::math_solver_tag<math_solver::MathSolver>{}};
    auto model = make_warm_start_test_model(dispatcher);

    std::array<SymLoadGenUpdate, n_warm_start_scenarios> const load_updates{{
        {.id = load_id, .p_specified = 5.0e5, .q_specified = 2.0e5},
        {.id = load_id, .p_specified = 5.0e5, .q_specified = 2.0e5},
    }};
    auto const& metadata = meta_data::meta_data_gen::meta_data;
    ConstDataset update{true, n_warm_start_scenarios, "update", metadata};
    update.add_buffer("sym_load", 1, n_warm_start_scenarios, nullptr, load_updates.data());
    MutableDataset const output{true, n_warm_start_scenarios, "sym_output", metadata};

    std::array<ModelStateRequest, n_warm_start_scenarios> const requests{
        {{.nodal_state = true}, {.nodal_state = true}}};
    std::vector<std::optional<ModelStateOutput>> state_outputs(n_warm_start_scenarios);
    auto options = MainModelOptions{};
    options.calculation_method = CalculationMethod::newton_raphson;
    options.batch_initialization = initialization;
    model.calculate_with_state(options, output, update, requests, state_outputs);
    return state_outputs;
}

std::vector<std::optional<ModelStateOutput>> calculate_batch_with_failed_scenario(BatchInitialization initialization) {
    constexpr Idx n_batch_scenarios = 3;
    MathSolverDispatcher const dispatcher{math_solver::math_solver_tag<math_solver::MathSolver>{}};
    auto model = make_warm_start_test_model(dispatcher);

    std::array<NodeUpdate, n_batch_scenarios> const node_updates{{
        {.id = 1, .u_pu = 0.7, .u_angle = 0.0},
        {.id = 1, .u_pu = -1.0, .u_angle = 0.0},
        {.id = 1, .u_pu = 0.7, .u_angle = 0.0},
    }};
    std::array<SymLoadGenUpdate, n_batch_scenarios> const load_updates{{
        {.id = load_id, .p_specified = 5.0e5, .q_specified = 2.0e5},
        {.id = load_id, .p_specified = 5.0e5, .q_specified = 2.0e5},
        {.id = load_id, .p_specified = 5.0e5, .q_specified = 2.0e5},
    }};
    auto const& metadata = meta_data::meta_data_gen::meta_data;
    ConstDataset update{true, n_batch_scenarios, "update", metadata};
    update.add_buffer("node", 1, n_batch_scenarios, nullptr, node_updates.data());
    update.add_buffer("sym_load", 1, n_batch_scenarios, nullptr, load_updates.data());
    MutableDataset const output{true, n_batch_scenarios, "sym_output", metadata};

    std::array<ModelStateRequest, n_batch_scenarios> const requests{
        {{.nodal_state = true}, {.nodal_state = true}, {.nodal_state = true}}};
    std::vector<std::optional<ModelStateOutput>> state_outputs(n_batch_scenarios);
    auto options = MainModelOptions{};
    options.calculation_method = CalculationMethod::newton_raphson;
    options.batch_initialization = initialization;
    CHECK_THROWS_AS(model.calculate_with_state(options, output, update, requests, state_outputs),
                    BatchCalculationError);
    return state_outputs;
}

std::vector<std::optional<ModelStateOutput>> calculate_batch_after_failed_initial_voltage_update() {
    constexpr Idx n_scenarios = 2;
    MathSolverDispatcher const dispatcher{math_solver::math_solver_tag<math_solver::MathSolver>{}};
    auto model = make_warm_start_test_model(dispatcher, false);

    std::array<NodeUpdate, n_scenarios> const node_updates{{
        {.id = 1, .u_pu = -1.0, .u_angle = 0.0},
        {.id = 1},
    }};
    auto const& metadata = meta_data::meta_data_gen::meta_data;
    ConstDataset update{true, n_scenarios, "update", metadata};
    update.add_buffer("node", 1, n_scenarios, nullptr, node_updates.data());
    MutableDataset const output{true, n_scenarios, "sym_output", metadata};

    std::array<ModelStateRequest, n_scenarios> const requests{
        {{.nodal_state = true}, {.nodal_state = true}}};
    std::vector<std::optional<ModelStateOutput>> state_outputs(n_scenarios);
    auto options = MainModelOptions{};
    options.threading = -1;
    CHECK_THROWS_AS(model.calculate_with_state(options, output, update, requests, state_outputs), BatchCalculationError);
    return state_outputs;
}
} // namespace

TEST_CASE("Batch power flow warm start uses the previous scenario solution") {
    auto const independent = calculate_batch(BatchInitialization::independent);
    auto const warm = calculate_batch(BatchInitialization::previous_scenario);

    for (Idx scenario = 0; scenario < n_warm_start_scenarios; ++scenario) {
        REQUIRE(independent[scenario].has_value());
        REQUIRE(warm[scenario].has_value());
        REQUIRE(independent[scenario]->groups.size() == 1);
        REQUIRE(warm[scenario]->groups.size() == 1);
        REQUIRE_FALSE(independent[scenario]->groups[0].nodal_states.empty());
        REQUIRE_FALSE(warm[scenario]->groups[0].nodal_states.empty());
    }

    auto const& independent_first = independent[0]->groups[0].nodal_states;
    auto const& warm_first = warm[0]->groups[0].nodal_states;
    auto const& independent_second = independent[1]->groups[0].nodal_states;
    auto const& warm_second = warm[1]->groups[0].nodal_states;

    CHECK(warm_first.size() == independent_first.size());
    CHECK(warm_second.size() < independent_second.size());

    auto const& independent_solution = independent_second.back();
    auto const& warm_solution = warm_second.back();
    REQUIRE(independent_solution.voltage_magnitude.size() == warm_solution.voltage_magnitude.size());
    REQUIRE(independent_solution.voltage_angle.size() == warm_solution.voltage_angle.size());
    for (size_t bus = 0; bus < independent_solution.voltage_magnitude.size(); ++bus) {
        CHECK(warm_solution.voltage_magnitude[bus] ==
              doctest::Approx(independent_solution.voltage_magnitude[bus]).epsilon(1e-8));
        CHECK(warm_solution.voltage_angle[bus] ==
              doctest::Approx(independent_solution.voltage_angle[bus]).epsilon(1e-8));
    }
}

TEST_CASE("Batch power flow clears its warm start after a failed scenario") {
    auto const warm = calculate_batch_with_failed_scenario(BatchInitialization::previous_scenario);

    REQUIRE(warm[0].has_value());
    CHECK_FALSE(warm[1].has_value());
    REQUIRE(warm[2].has_value());
    REQUIRE(warm[0]->groups.size() == 1);
    REQUIRE(warm[2]->groups.size() == 1);
    auto const& first_scenario = warm[0]->groups[0].nodal_states;
    auto const& scenario_after_failure = warm[2]->groups[0].nodal_states;
    REQUIRE_FALSE(first_scenario.empty());
    REQUIRE_FALSE(scenario_after_failure.empty());
    CHECK(scenario_after_failure.size() == first_scenario.size());
}

TEST_CASE("Batch rollback restores an unset initial voltage after a failed update") {
    auto const states = calculate_batch_after_failed_initial_voltage_update();

    REQUIRE(states.size() == 2);
    CHECK_FALSE(states[0].has_value());
    REQUIRE(states[1].has_value());
    REQUIRE(states[1]->groups.size() == 1);
    CHECK_FALSE(states[1]->groups[0].nodal_states.empty());
}
} // namespace power_grid_model
