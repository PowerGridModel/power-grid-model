// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include <power_grid_model/validation/validation.hpp>

#include <power_grid_model/auxiliary/dataset.hpp>
#include <power_grid_model/auxiliary/input.hpp>
#include <power_grid_model/auxiliary/meta_data_gen.hpp>
#include <power_grid_model/auxiliary/update.hpp>
#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/enum.hpp>
#include <power_grid_model/validation/issues.hpp>
#include <power_grid_model/validation/rules.hpp>

#include <doctest/doctest.h>

#include <array>
#include <limits>
#include <string>
#include <vector>

namespace {
using namespace power_grid_model;
using namespace power_grid_model::validation;
inline auto const& generated_meta_data = power_grid_model::meta_data::meta_data_gen::meta_data;

void check_issue(ValidationIssue const& issue, RuleCode rule, std::string const& component,
                 std::vector<std::string> const& fields, std::vector<ID> const& ids) {
    CHECK(issue.rule == rule);
    CHECK(issue.component == component);
    CHECK(issue.fields == fields);
    CHECK(issue.ids == ids);
    CHECK(issue.reference.empty());
    CHECK(issue.qualified_fields.empty());
    CHECK(issue.qualified_objects.empty());
}

void check_valid_report(ValidationReport const& report, bool is_batch) {
    CHECK(report.is_batch == is_batch);
    CHECK(report.valid());
    CHECK(report.scopes.empty());
}
} // namespace

TEST_CASE("Input validation accepts a valid row-based dataset") {
    std::array<NodeInput, 2> const nodes{{{.id = 1, .u_rated = 110.0}, {.id = 2, .u_rated = 110.0}}};
    std::array<LinkInput, 1> const links{{{.id = 10, .from_node = 1, .to_node = 2, .from_status = 1, .to_status = 1}}};
    ConstDataset dataset{false, 1, "input", generated_meta_data};
    dataset.add_buffer("node", nodes.size(), nodes.size(), nullptr, nodes.data());
    dataset.add_buffer("link", links.size(), links.size(), nullptr, links.data());

    auto const report = validate_input_dataset(dataset, {});

    check_valid_report(report, false);
}

TEST_CASE("Input validation integrates row-based datasets with the default registry") {
    std::array<NodeInput, 2> const nodes{{{.id = 1, .u_rated = 110.0}, {.id = 2, .u_rated = 110.0}}};
    std::array<LinkInput, 1> const links{{{.id = 10, .from_node = 1, .to_node = 2, .from_status = 2, .to_status = 1}}};
    ConstDataset dataset{false, 1, "input", generated_meta_data};
    dataset.add_buffer("node", nodes.size(), nodes.size(), nullptr, nodes.data());
    dataset.add_buffer("link", links.size(), links.size(), nullptr, links.data());

    auto const report = validate_input_dataset(dataset, {});

    CHECK_FALSE(report.is_batch);
    CHECK_FALSE(report.valid());
    REQUIRE(report.scopes.size() == 1);
    CHECK(report.scopes.front().scenario == na_Idx);
    REQUIRE(report.scopes.front().issues.size() == 1);
    check_issue(report.scopes.front().issues.front(), RuleCode::not_boolean, "link", {"from_status"}, {10});
}

TEST_CASE("Input validation integrates columnar datasets with the default registry") {
    std::array<ID, 2> const ids{1, 2};
    std::array<double, 2> const rated_voltages{110.0, 0.0};
    ConstDataset dataset{false, 1, "input", generated_meta_data};
    dataset.add_buffer("node", ids.size(), ids.size(), nullptr, nullptr);
    dataset.add_attribute_buffer("node", "id", ids.data());
    dataset.add_attribute_buffer("node", "u_rated", rated_voltages.data());

    auto const report = validate_input_dataset(dataset, {});

    CHECK_FALSE(report.is_batch);
    CHECK_FALSE(report.valid());
    REQUIRE(report.scopes.size() == 1);
    CHECK(report.scopes.front().scenario == na_Idx);
    REQUIRE(report.scopes.front().issues.size() == 1);
    check_issue(report.scopes.front().issues.front(), RuleCode::not_greater_than_zero, "node", {"u_rated"}, {2});
}

TEST_CASE("Input validation integrates dataset reference lookup with the default registry") {
    std::array<NodeInput, 1> const nodes{{{.id = 1, .u_rated = 110.0}}};
    std::array<LinkInput, 1> const links{{{.id = 10, .from_node = 99, .to_node = 1, .from_status = 1, .to_status = 1}}};
    ConstDataset dataset{false, 1, "input", generated_meta_data};
    dataset.add_buffer("node", nodes.size(), nodes.size(), nullptr, nodes.data());
    dataset.add_buffer("link", links.size(), links.size(), nullptr, links.data());

    auto const report = validate_input_dataset(dataset, {});

    CHECK_FALSE(report.is_batch);
    CHECK_FALSE(report.valid());
    REQUIRE(report.scopes.size() == 1);
    CHECK(report.scopes.front().scenario == na_Idx);
    REQUIRE(report.scopes.front().issues.size() == 1);
    check_issue(report.scopes.front().issues.front(), RuleCode::invalid_id, "link", {"from_node"}, {10});
}

TEST_CASE("Input validation reports an exact result for conditional default-registry rules") {
    std::array<NodeInput, 1> const nodes{{{.id = 1, .u_rated = 110.0}}};
    std::array<SymPowerSensorInput, 1> const sensors{{{.id = 20,
                                                       .measured_object = 1,
                                                       .measured_terminal_type = MeasuredTerminalType::node,
                                                       .power_sigma = 1.0,
                                                       .p_measured = power_grid_model::nan,
                                                       .q_measured = power_grid_model::nan}}};
    ConstDataset dataset{false, 1, "input", generated_meta_data};
    dataset.add_buffer("node", nodes.size(), nodes.size(), nullptr, nodes.data());
    dataset.add_buffer("sym_power_sensor", sensors.size(), sensors.size(), nullptr, sensors.data());

    auto const power_flow_report =
        validate_input_dataset(dataset, {.calculation_type = CalculationType::power_flow,
                                         .calculation_symmetry = CalculationSymmetry::symmetric});
    auto const state_estimation_report =
        validate_input_dataset(dataset, {.calculation_type = CalculationType::state_estimation,
                                         .calculation_symmetry = CalculationSymmetry::symmetric});

    check_valid_report(power_flow_report, false);
    CHECK_FALSE(state_estimation_report.valid());
    REQUIRE(state_estimation_report.scopes.size() == 1);
    CHECK(state_estimation_report.scopes.front().scenario == na_Idx);
    REQUIRE(state_estimation_report.scopes.front().issues.size() == 2);
    check_issue(state_estimation_report.scopes.front().issues[0], RuleCode::missing_value, "sym_power_sensor",
                {"p_measured"}, {20});
    check_issue(state_estimation_report.scopes.front().issues[1], RuleCode::missing_value, "sym_power_sensor",
                {"q_measured"}, {20});
}

TEST_CASE("Input validation integrates a specialized cross-component rule") {
    std::array<NodeInput, 1> const nodes{{{.id = 1, .u_rated = 110.0}}};
    std::array<LineInput, 1> const lines{{{.id = 10,
                                           .from_node = 1,
                                           .to_node = 1,
                                           .from_status = 1,
                                           .to_status = 1,
                                           .r1 = 1.0,
                                           .x1 = 1.0,
                                           .c1 = 1.0,
                                           .tan1 = 1.0,
                                           .r0 = 1.0,
                                           .x0 = 1.0,
                                           .c0 = 1.0,
                                           .tan0 = 1.0}}};
    std::array<SymPowerSensorInput, 1> const power_sensors{
        {{.id = 20,
          .measured_object = 10,
          .measured_terminal_type = MeasuredTerminalType::branch_from,
          .power_sigma = 1.0,
          .p_measured = 1.0,
          .q_measured = 0.0}}};
    std::array<SymCurrentSensorInput, 1> const current_sensors{
        {{.id = 21,
          .measured_object = 10,
          .measured_terminal_type = MeasuredTerminalType::branch_from,
          .angle_measurement_type = AngleMeasurementType::local_angle,
          .i_sigma = 1.0,
          .i_angle_sigma = 1.0,
          .i_measured = 1.0,
          .i_angle_measured = 0.0}}};
    ConstDataset dataset{false, 1, "input", generated_meta_data};
    dataset.add_buffer("node", nodes.size(), nodes.size(), nullptr, nodes.data());
    dataset.add_buffer("line", lines.size(), lines.size(), nullptr, lines.data());
    dataset.add_buffer("sym_power_sensor", power_sensors.size(), power_sensors.size(), nullptr, power_sensors.data());
    dataset.add_buffer("sym_current_sensor", current_sensors.size(), current_sensors.size(), nullptr,
                       current_sensors.data());

    auto const report = validate_input_dataset(dataset, {.calculation_type = CalculationType::state_estimation,
                                                         .calculation_symmetry = CalculationSymmetry::symmetric});

    CHECK_FALSE(report.is_batch);
    CHECK_FALSE(report.valid());
    REQUIRE(report.scopes.size() == 1);
    CHECK(report.scopes.front().scenario == na_Idx);
    REQUIRE(report.scopes.front().issues.size() == 1);
    auto const& issue = report.scopes.front().issues.front();
    CHECK(issue.rule == RuleCode::mixed_power_current_sensor);
    CHECK(issue.component.empty());
    CHECK(issue.ids.empty());
    CHECK(issue.fields.empty());
    CHECK(issue.reference.empty());
    REQUIRE(issue.qualified_fields.size() == 4);
    CHECK(issue.qualified_fields[0].component == "sym_power_sensor");
    CHECK(issue.qualified_fields[0].field == "measured_object");
    CHECK(issue.qualified_fields[1].component == "sym_power_sensor");
    CHECK(issue.qualified_fields[1].field == "measured_terminal_type");
    CHECK(issue.qualified_fields[2].component == "sym_current_sensor");
    CHECK(issue.qualified_fields[2].field == "measured_object");
    CHECK(issue.qualified_fields[3].component == "sym_current_sensor");
    CHECK(issue.qualified_fields[3].field == "measured_terminal_type");
    REQUIRE(issue.qualified_objects.size() == 2);
    CHECK(issue.qualified_objects[0].component == "sym_power_sensor");
    CHECK(issue.qualified_objects[0].id == 20);
    CHECK(issue.qualified_objects[1].component == "sym_current_sensor");
    CHECK(issue.qualified_objects[1].id == 21);
}

TEST_CASE("Batch validation accepts a valid sparse update dataset") {
    std::array<NodeInput, 2> const nodes{{{.id = 1, .u_rated = 110.0}, {.id = 2, .u_rated = 110.0}}};
    std::array<LinkInput, 1> const links{{{.id = 10, .from_node = 1, .to_node = 2, .from_status = 1, .to_status = 1}}};
    std::array<Idx, 4> const indptr{0, 1, 1, 2};
    std::array<BranchUpdate, 2> const updates{{{.id = 10, .from_status = 0, .to_status = power_grid_model::na_IntS},
                                               {.id = 10, .from_status = 1, .to_status = power_grid_model::na_IntS}}};
    ConstDataset input{false, 1, "input", generated_meta_data};
    input.add_buffer("node", nodes.size(), nodes.size(), nullptr, nodes.data());
    input.add_buffer("link", links.size(), links.size(), nullptr, links.data());
    ConstDataset update{true, 3, "update", generated_meta_data};
    update.add_buffer("link", -1, updates.size(), indptr.data(), updates.data());

    auto const report = validate_batch_data(input, update, {});

    check_valid_report(report, true);
}

TEST_CASE("Batch validation validates updated object references") {
    std::array<NodeInput, 1> const nodes{{{.id = 1, .u_rated = 110.0}}};
    std::array<FaultInput, 1> const faults{{{.id = 20,
                                             .status = 1,
                                             .fault_type = FaultType::three_phase,
                                             .fault_phase = FaultPhase::abc,
                                             .fault_object = 1,
                                             .r_f = 0.0,
                                             .x_f = 0.0}}};
    std::array<FaultUpdate, 1> const updates{{{.id = 20, .fault_object = 99}}};
    ConstDataset input{false, 1, "input", generated_meta_data};
    input.add_buffer("node", nodes.size(), nodes.size(), nullptr, nodes.data());
    input.add_buffer("fault", faults.size(), faults.size(), nullptr, faults.data());
    ConstDataset update{true, 1, "update", generated_meta_data};
    update.add_buffer("fault", updates.size(), updates.size(), nullptr, updates.data());

    auto const report = validate_batch_data(
        input, update,
        {.calculation_type = CalculationType::short_circuit, .calculation_symmetry = CalculationSymmetry::symmetric});

    CHECK(report.is_batch);
    CHECK_FALSE(report.valid());
    REQUIRE(report.scopes.size() == 1);
    CHECK(report.scopes.front().scenario == 0);
    REQUIRE(report.scopes.front().issues.size() == 1);
    check_issue(report.scopes.front().issues.front(), RuleCode::invalid_id, "fault", {"fault_object"}, {20});
}

TEST_CASE("Batch validation combines base cleanup with scenario reporting") {
    std::array<NodeInput, 1> const nodes{{{.id = 1, .u_rated = 110.0}}};
    std::array<LineInput, 1> const lines{{{.id = 10,
                                           .from_node = 1,
                                           .to_node = 1,
                                           .from_status = 2,
                                           .to_status = 1,
                                           .r1 = std::numeric_limits<double>::infinity(),
                                           .x1 = 1.0,
                                           .c1 = 1.0,
                                           .tan1 = 1.0,
                                           .r0 = 1.0,
                                           .x0 = 1.0,
                                           .c0 = 1.0,
                                           .tan0 = 1.0}}};
    std::array<BranchUpdate, 2> const updates{{{.id = 10, .from_status = 0, .to_status = power_grid_model::na_IntS},
                                               {.id = 10, .from_status = 2, .to_status = power_grid_model::na_IntS}}};
    ConstDataset input{false, 1, "input", generated_meta_data};
    input.add_buffer("node", nodes.size(), nodes.size(), nullptr, nodes.data());
    input.add_buffer("line", lines.size(), lines.size(), nullptr, lines.data());
    ConstDataset update{true, 2, "update", generated_meta_data};
    update.add_buffer("line", 1, updates.size(), nullptr, updates.data());

    auto const report = validate_batch_data(input, update, {});

    CHECK(report.is_batch);
    CHECK_FALSE(report.valid());
    REQUIRE(report.scopes.size() == 2);

    CHECK(report.scopes[0].scenario == na_Idx);
    REQUIRE(report.scopes[0].issues.size() == 1);
    check_issue(report.scopes[0].issues.front(), RuleCode::infinity, "line", {"r1"}, {10});

    CHECK(report.scopes[1].scenario == 1);
    REQUIRE(report.scopes[1].issues.size() == 1);
    check_issue(report.scopes[1].issues.front(), RuleCode::not_boolean, "line", {"from_status"}, {10});
}

TEST_CASE("Batch validation composes partial updates into effective multi-field values") {
    std::array<NodeInput, 1> const nodes{{{.id = 1, .u_rated = 110.0}}};
    std::array<SymPowerSensorInput, 1> const sensors{{{.id = 20,
                                                       .measured_object = 1,
                                                       .measured_terminal_type = MeasuredTerminalType::node,
                                                       .power_sigma = 1.0,
                                                       .p_measured = 1.0,
                                                       .q_measured = 2.0}}};
    std::array<SymPowerSensorUpdate, 2> const updates{
        {{.id = 20, .power_sigma = power_grid_model::nan, .p_sigma = 0.5, .q_sigma = power_grid_model::nan},
         {.id = 20, .power_sigma = 1.0, .p_sigma = power_grid_model::nan, .q_sigma = power_grid_model::nan}}};
    ConstDataset input{false, 1, "input", generated_meta_data};
    input.add_buffer("node", nodes.size(), nodes.size(), nullptr, nodes.data());
    input.add_buffer("sym_power_sensor", sensors.size(), sensors.size(), nullptr, sensors.data());
    ConstDataset update{true, 2, "update", generated_meta_data};
    update.add_buffer("sym_power_sensor", 1, updates.size(), nullptr, updates.data());

    auto const report = validate_batch_data(input, update,
                                            {.calculation_type = CalculationType::state_estimation,
                                             .calculation_symmetry = CalculationSymmetry::symmetric});

    CHECK(report.is_batch);
    CHECK_FALSE(report.valid());
    REQUIRE(report.scopes.size() == 1);
    CHECK(report.scopes.front().scenario == 0);
    REQUIRE(report.scopes.front().issues.size() == 1);
    check_issue(report.scopes.front().issues.front(), RuleCode::pq_sigma_pair, "sym_power_sensor",
                {"p_sigma", "q_sigma"}, {20});
}
