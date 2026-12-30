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
#include <power_grid_model/validation/options.hpp>
#include <power_grid_model/validation/rules.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

using InputValidationFunction = power_grid_model::validation::ValidationReport (*)(
    power_grid_model::ConstDataset const&, power_grid_model::validation::DataValidatorOptions const&);
static_assert(std::is_same_v<decltype(&power_grid_model::validation::validate_input_dataset), InputValidationFunction>);
using BatchValidationFunction = power_grid_model::validation::ValidationReport (*)(
    power_grid_model::ConstDataset const&, power_grid_model::ConstDataset const&,
    power_grid_model::validation::DataValidatorOptions const&);
static_assert(std::is_same_v<decltype(&power_grid_model::validation::validate_batch_data), BatchValidationFunction>);

TEST_CASE("Validation integration") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using meta_data::meta_data_gen::meta_data;

    SUBCASE("DataValidatorOptions defaults to unspecified calculation type and symmetry") {
        DataValidatorOptions const options{};

        CHECK_FALSE(options.calculation_type.has_value());
        CHECK_FALSE(options.calculation_symmetry.has_value());
    }

    SUBCASE("batch validation keeps base findings outside the update fields") {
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
        std::array<BranchUpdate, 1> const updates{{{.id = 10, .from_status = 0, .to_status = 1}}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("node", nodes.size(), nodes.size(), nullptr, nodes.data());
        input_dataset.add_buffer("line", lines.size(), lines.size(), nullptr, lines.data());
        ConstDataset update_dataset{true, 1, "update", meta_data};
        update_dataset.add_buffer("line", updates.size(), updates.size(), nullptr, updates.data());

        auto const report = validate_batch_data(input_dataset, update_dataset, {});

        CHECK(report.is_batch);
        CHECK_FALSE(report.is_valid);
        REQUIRE(report.scopes.size() == 1);
        CHECK(report.scopes.front().scenario == na_Idx);
        REQUIRE(report.scopes.front().issues.size() == 1);
        CHECK(report.scopes.front().issues.front().rule == RuleCode::infinity);
        CHECK(report.scopes.front().issues.front().component == "line");
        CHECK(report.scopes.front().issues.front().fields == std::vector<std::string>{"r1"});
    }

    SUBCASE("input validation applies default registry rules with generated metadata") {
        std::array<NodeInput, 2> const nodes{{{.id = 1, .u_rated = 1.0}, {.id = 2, .u_rated = 1.0}}};
        std::vector<LinkInput> const links{{.id = 10, .from_node = 1, .to_node = 2, .from_status = 2, .to_status = 1}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("node", nodes.size(), nodes.size(), nullptr, nodes.data());
        input_dataset.add_buffer("link", links.size(), links.size(), nullptr, links.data());

        auto const report = validate_input_dataset(input_dataset, {});

        CHECK_FALSE(report.is_batch);
        CHECK_FALSE(report.valid());
        REQUIRE(report.scopes.size() == 1);
        CHECK(report.scopes.front().scenario == na_Idx);
        REQUIRE(report.scopes.front().issues.size() == 1);
        auto const from_status = report.scopes.front().issues.front();
        CHECK(from_status.rule == RuleCode::not_boolean);
        CHECK(from_status.component == "link");
        CHECK(from_status.fields == std::vector<std::string>{"from_status"});
        CHECK(from_status.ids == std::vector<ID>{10});
    }

    SUBCASE("input validation reports line multi-field issues") {
        std::vector<LineInput> const lines{{.id = 10,
                                            .from_node = 1,
                                            .to_node = 2,
                                            .from_status = 1,
                                            .to_status = 1,
                                            .r1 = 0.0,
                                            .x1 = 0.0,
                                            .c1 = 1.0,
                                            .tan1 = 0.0,
                                            .i_n = 1.0}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("line", lines.size(), lines.size(), nullptr, lines.data());

        auto const report =
            validate_input_dataset(input_dataset, {.calculation_type = CalculationType::power_flow,
                                                   .calculation_symmetry = CalculationSymmetry::symmetric});

        REQUIRE(report.scopes.size() == 1);
        auto const& issues = report.scopes.front().issues;
        auto const issue = std::ranges::find_if(
            issues, [](ValidationIssue const& value) { return value.rule == RuleCode::two_values_zero; });
        REQUIRE(issue != issues.end());
        CHECK(issue->fields == std::vector<std::string>{"r1", "x1"});
        CHECK(issue->ids == std::vector<ID>{10});
    }

    SUBCASE("input validation reports asymmetric power sigma phase mismatches") {
        std::vector<AsymPowerSensorInput> const sensors{
            {.id = 20,
             .measured_object = 1,
             .measured_terminal_type = MeasuredTerminalType::node,
             .power_sigma = power_grid_model::nan,
             .p_measured = RealValue<asymmetric_t>{1.0},
             .q_measured = RealValue<asymmetric_t>{2.0},
             .p_sigma = RealValue<asymmetric_t>{1.0, power_grid_model::nan, 1.0},
             .q_sigma = RealValue<asymmetric_t>{1.0, power_grid_model::nan, 1.0}}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("asym_power_sensor", sensors.size(), sensors.size(), nullptr, sensors.data());

        auto const report =
            validate_input_dataset(input_dataset, {.calculation_type = CalculationType::state_estimation,
                                                   .calculation_symmetry = CalculationSymmetry::asymmetric});

        REQUIRE(report.scopes.size() == 1);
        auto const& issues = report.scopes.front().issues;
        auto const issue = std::ranges::find_if(
            issues, [](ValidationIssue const& value) { return value.rule == RuleCode::pq_sigma_pair; });
        REQUIRE(issue != issues.end());
        CHECK(issue->fields == std::vector<std::string>{"p_sigma", "q_sigma"});
        CHECK(issue->ids == std::vector<ID>{20});
    }

    SUBCASE("input validation reports dynamic transformer ratios") {
        std::vector<TransformerInput> const transformers{{.id = 30,
                                                          .from_node = 1,
                                                          .to_node = 2,
                                                          .from_status = 1,
                                                          .to_status = 1,
                                                          .u1 = 10e3,
                                                          .u2 = 10e3,
                                                          .sn = 100.0,
                                                          .uk = 0.01,
                                                          .pk = 2.0,
                                                          .i0 = 0.001,
                                                          .p0 = 0.2,
                                                          .winding_from = WindingType::wye,
                                                          .winding_to = WindingType::wye,
                                                          .clock = 0,
                                                          .tap_side = BranchSide::from,
                                                          .tap_min = -2,
                                                          .tap_max = 2,
                                                          .tap_size = 1.0}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("transformer", transformers.size(), transformers.size(), nullptr, transformers.data());

        auto const report =
            validate_input_dataset(input_dataset, {.calculation_type = CalculationType::power_flow,
                                                   .calculation_symmetry = CalculationSymmetry::symmetric});

        REQUIRE(report.scopes.size() == 1);
        std::vector<std::vector<std::string>> fields;
        for (auto const& issue : report.scopes.front().issues) {
            if (issue.rule == RuleCode::not_greater_or_equal) {
                fields.push_back(issue.fields);
            }
        }
        std::ranges::sort(fields);
        CHECK(fields == std::vector<std::vector<std::string>>{{"i0", "p0", "sn"}, {"uk", "pk", "sn"}});
    }

    SUBCASE("input validation reports three-winding ratio references") {
        std::vector<ThreeWindingTransformerInput> const transformers{{.id = 31,
                                                                      .node_1 = 1,
                                                                      .node_2 = 2,
                                                                      .node_3 = 3,
                                                                      .status_1 = 1,
                                                                      .status_2 = 1,
                                                                      .status_3 = 1,
                                                                      .u1 = 10e3,
                                                                      .u2 = 10e3,
                                                                      .u3 = 10e3,
                                                                      .sn_1 = 100.0,
                                                                      .sn_2 = 100.0,
                                                                      .sn_3 = 200.0,
                                                                      .uk_12 = 0.01,
                                                                      .uk_13 = 0.1,
                                                                      .uk_23 = 0.1,
                                                                      .pk_12 = 2.0,
                                                                      .pk_13 = 1.0,
                                                                      .pk_23 = 1.0,
                                                                      .i0 = 0.01,
                                                                      .p0 = 0.0,
                                                                      .winding_1 = WindingType::wye,
                                                                      .winding_2 = WindingType::wye,
                                                                      .winding_3 = WindingType::wye,
                                                                      .clock_12 = 0,
                                                                      .clock_13 = 0,
                                                                      .tap_side = Branch3Side::side_1,
                                                                      .tap_min = -2,
                                                                      .tap_max = 2,
                                                                      .tap_size = 1.0}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("three_winding_transformer", transformers.size(), transformers.size(), nullptr,
                                 transformers.data());

        auto const report =
            validate_input_dataset(input_dataset, {.calculation_type = CalculationType::power_flow,
                                                   .calculation_symmetry = CalculationSymmetry::symmetric});

        REQUIRE(report.scopes.size() == 1);
        std::vector<std::vector<std::string>> fields;
        for (auto const& issue : report.scopes.front().issues) {
            if (issue.rule == RuleCode::not_greater_or_equal) {
                fields.push_back(issue.fields);
            }
        }
        std::ranges::sort(fields);
        CHECK(fields == std::vector<std::vector<std::string>>{{"uk_12", "pk_12", "sn_1"}, {"uk_12", "pk_12", "sn_2"}});
    }

    SUBCASE("input validation reports voltage regulator limit ordering") {
        std::vector<VoltageRegulatorInput> const regulators{
            {.id = 32, .regulated_object = 1, .status = 1, .u_ref = 1.0, .q_min = 2.0, .q_max = 1.0}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("voltage_regulator", regulators.size(), regulators.size(), nullptr, regulators.data());

        auto const report =
            validate_input_dataset(input_dataset, {.calculation_type = CalculationType::power_flow,
                                                   .calculation_symmetry = CalculationSymmetry::symmetric});

        REQUIRE(report.scopes.size() == 1);
        auto const issue = std::ranges::find_if(report.scopes.front().issues, [](ValidationIssue const& value) {
            return value.rule == RuleCode::not_greater_or_equal;
        });
        REQUIRE(issue != report.scopes.front().issues.end());
        CHECK(issue->fields == std::vector<std::string>{"q_max", "q_min"});
        CHECK(issue->reference.empty());
    }

    SUBCASE("input validation reports inconsistent current angle types") {
        std::vector<SymCurrentSensorInput> const sensors{{.id = 40,
                                                          .measured_object = 10,
                                                          .measured_terminal_type = MeasuredTerminalType::branch_from,
                                                          .angle_measurement_type = AngleMeasurementType::local_angle,
                                                          .i_sigma = 1.0,
                                                          .i_angle_sigma = 1.0,
                                                          .i_measured = 1.0,
                                                          .i_angle_measured = 0.0},
                                                         {.id = 41,
                                                          .measured_object = 10,
                                                          .measured_terminal_type = MeasuredTerminalType::branch_from,
                                                          .angle_measurement_type = AngleMeasurementType::global_angle,
                                                          .i_sigma = 1.0,
                                                          .i_angle_sigma = 1.0,
                                                          .i_measured = 1.0,
                                                          .i_angle_measured = 0.0}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("sym_current_sensor", sensors.size(), sensors.size(), nullptr, sensors.data());

        auto const report =
            validate_input_dataset(input_dataset, {.calculation_type = CalculationType::state_estimation,
                                                   .calculation_symmetry = CalculationSymmetry::symmetric});

        REQUIRE(report.scopes.size() == 1);
        auto const issue = std::ranges::find_if(report.scopes.front().issues, [](ValidationIssue const& value) {
            return value.rule == RuleCode::mixed_current_angle_measurement_type;
        });
        REQUIRE(issue != report.scopes.front().issues.end());
        CHECK(issue->ids == std::vector<ID>{40, 41});
    }

    SUBCASE("columnar current sensors report inconsistent angle types") {
        std::array<ID, 2> const ids{42, 43};
        std::array<ID, 2> const measured_objects{10, 10};
        std::array<MeasuredTerminalType, 2> const terminal_types{MeasuredTerminalType::branch_from,
                                                                 MeasuredTerminalType::branch_from};
        std::array<AngleMeasurementType, 2> const angle_types{AngleMeasurementType::local_angle,
                                                              AngleMeasurementType::global_angle};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("sym_current_sensor", ids.size(), ids.size(), nullptr, nullptr);
        input_dataset.add_attribute_buffer("sym_current_sensor", "id", ids.data());
        input_dataset.add_attribute_buffer("sym_current_sensor", "measured_object", measured_objects.data());
        input_dataset.add_attribute_buffer("sym_current_sensor", "measured_terminal_type", terminal_types.data());
        input_dataset.add_attribute_buffer("sym_current_sensor", "angle_measurement_type", angle_types.data());

        auto const report =
            validate_input_dataset(input_dataset, {.calculation_type = CalculationType::state_estimation,
                                                   .calculation_symmetry = CalculationSymmetry::symmetric});

        REQUIRE(report.scopes.size() == 1);
        auto const issue = std::ranges::find_if(report.scopes.front().issues, [](ValidationIssue const& value) {
            return value.rule == RuleCode::mixed_current_angle_measurement_type;
        });
        REQUIRE(issue != report.scopes.front().issues.end());
        CHECK(issue->ids == std::vector<ID>{42, 43});
    }

    SUBCASE("input validation reports mixed power and current sensors with qualified objects") {
        std::vector<SymPowerSensorInput> const power_sensors{
            {.id = 50,
             .measured_object = 10,
             .measured_terminal_type = MeasuredTerminalType::branch_from,
             .power_sigma = 1.0,
             .p_measured = 1.0,
             .q_measured = 0.0}};
        std::vector<SymCurrentSensorInput> const current_sensors{
            {.id = 51,
             .measured_object = 10,
             .measured_terminal_type = MeasuredTerminalType::branch_from,
             .angle_measurement_type = AngleMeasurementType::local_angle,
             .i_sigma = 1.0,
             .i_angle_sigma = 1.0,
             .i_measured = 1.0,
             .i_angle_measured = 0.0}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("sym_power_sensor", power_sensors.size(), power_sensors.size(), nullptr,
                                 power_sensors.data());
        input_dataset.add_buffer("sym_current_sensor", current_sensors.size(), current_sensors.size(), nullptr,
                                 current_sensors.data());

        auto const report =
            validate_input_dataset(input_dataset, {.calculation_type = CalculationType::state_estimation,
                                                   .calculation_symmetry = CalculationSymmetry::symmetric});

        REQUIRE(report.scopes.size() == 1);
        auto const issue = std::ranges::find_if(report.scopes.front().issues, [](ValidationIssue const& value) {
            return value.rule == RuleCode::mixed_power_current_sensor;
        });
        REQUIRE(issue != report.scopes.front().issues.end());
        REQUIRE(issue->qualified_objects.size() == 2);
        CHECK(issue->qualified_objects[0].component == "sym_power_sensor");
        CHECK(issue->qualified_objects[0].id == 50);
        CHECK(issue->qualified_objects[1].component == "sym_current_sensor");
        CHECK(issue->qualified_objects[1].id == 51);
    }

    SUBCASE("input validation requires a voltage angle for global current measurements") {
        std::vector<SymCurrentSensorInput> const current_sensors{
            {.id = 60,
             .measured_object = 10,
             .measured_terminal_type = MeasuredTerminalType::branch_from,
             .angle_measurement_type = AngleMeasurementType::global_angle,
             .i_sigma = 1.0,
             .i_angle_sigma = 1.0,
             .i_measured = 1.0,
             .i_angle_measured = 0.0}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("sym_current_sensor", current_sensors.size(), current_sensors.size(), nullptr,
                                 current_sensors.data());

        auto const report =
            validate_input_dataset(input_dataset, {.calculation_type = CalculationType::state_estimation,
                                                   .calculation_symmetry = CalculationSymmetry::symmetric});

        REQUIRE(report.scopes.size() == 1);
        auto const issue = std::ranges::find_if(report.scopes.front().issues, [](ValidationIssue const& value) {
            return value.rule == RuleCode::missing_voltage_angle_measurement;
        });
        REQUIRE(issue != report.scopes.front().issues.end());
        REQUIRE(issue->qualified_objects.size() == 1);
        CHECK(issue->qualified_objects.front().component == "sym_current_sensor");
        CHECK(issue->qualified_objects.front().id == 60);
    }

    SUBCASE("input validation checks voltage regulator targets and node u_ref") {
        std::vector<LoadGenInput<symmetric_t>> const loads{
            {.id = 70, .node = 1, .status = 1, .type = LoadGenType::const_i, .p_specified = 0.0, .q_specified = 0.0}};
        std::vector<VoltageRegulatorInput> const regulators{
            {.id = 71, .regulated_object = 70, .status = 1, .u_ref = 1.0, .q_min = -1.0, .q_max = 1.0}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("sym_load", loads.size(), loads.size(), nullptr, loads.data());
        input_dataset.add_buffer("voltage_regulator", regulators.size(), regulators.size(), nullptr, regulators.data());

        auto const report =
            validate_input_dataset(input_dataset, {.calculation_type = CalculationType::power_flow,
                                                   .calculation_symmetry = CalculationSymmetry::symmetric});

        REQUIRE(report.scopes.size() == 1);
        auto const issue = std::ranges::find_if(report.scopes.front().issues, [](ValidationIssue const& value) {
            return value.rule == RuleCode::invalid_voltage_regulation &&
                   value.fields == std::vector<std::string>{"regulated_object"};
        });
        REQUIRE(issue != report.scopes.front().issues.end());
        CHECK(issue->ids == std::vector<ID>{71});
    }

    SUBCASE("input validation reports unresolved regulator targets only as invalid IDs") {
        std::vector<VoltageRegulatorInput> const regulators{
            {.id = 71, .regulated_object = 999, .status = 1, .u_ref = 1.0, .q_min = -1.0, .q_max = 1.0}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("voltage_regulator", regulators.size(), regulators.size(), nullptr, regulators.data());

        auto const report =
            validate_input_dataset(input_dataset, {.calculation_type = CalculationType::power_flow,
                                                   .calculation_symmetry = CalculationSymmetry::symmetric});

        REQUIRE(report.scopes.size() == 1);
        auto const& issues = report.scopes.front().issues;
        auto const invalid_id = std::ranges::find_if(issues, [](ValidationIssue const& value) {
            return value.rule == RuleCode::invalid_id && value.fields == std::vector<std::string>{"regulated_object"};
        });
        REQUIRE(invalid_id != issues.end());
        CHECK(invalid_id->ids == std::vector<ID>{71});
        CHECK(std::ranges::none_of(issues, [](ValidationIssue const& value) {
            return value.rule == RuleCode::invalid_voltage_regulation &&
                   value.fields == std::vector<std::string>{"regulated_object"};
        }));
    }

    SUBCASE("input validation applies transformer clock and fault phase rules") {
        std::vector<TransformerInput> const transformers{{.id = 72,
                                                          .from_node = 1,
                                                          .to_node = 2,
                                                          .from_status = 1,
                                                          .to_status = 1,
                                                          .u1 = 10e3,
                                                          .u2 = 10e3,
                                                          .sn = 100.0,
                                                          .uk = 0.1,
                                                          .pk = 1.0,
                                                          .i0 = 0.1,
                                                          .p0 = 1.0,
                                                          .winding_from = WindingType::wye,
                                                          .winding_to = WindingType::wye_n,
                                                          .clock = 1,
                                                          .tap_side = BranchSide::from,
                                                          .tap_min = -2,
                                                          .tap_max = 2,
                                                          .tap_size = 1.0}};
        std::vector<FaultInput> const faults{{.id = 73,
                                              .status = 1,
                                              .fault_type = FaultType::three_phase,
                                              .fault_phase = FaultPhase::a,
                                              .fault_object = 1,
                                              .r_f = 0.0,
                                              .x_f = 0.0}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("transformer", transformers.size(), transformers.size(), nullptr, transformers.data());
        input_dataset.add_buffer("fault", faults.size(), faults.size(), nullptr, faults.data());

        auto const report =
            validate_input_dataset(input_dataset, {.calculation_type = CalculationType::short_circuit,
                                                   .calculation_symmetry = CalculationSymmetry::symmetric});

        REQUIRE(report.scopes.size() == 1);
        CHECK(std::ranges::any_of(report.scopes.front().issues, [](ValidationIssue const& value) {
            return value.rule == RuleCode::transformer_clock && value.ids == std::vector<ID>{72};
        }));
        CHECK(std::ranges::any_of(report.scopes.front().issues, [](ValidationIssue const& value) {
            return value.rule == RuleCode::fault_phase && value.ids == std::vector<ID>{73};
        }));
    }
}

TEST_CASE("Input validation reports remaining rule and ID findings") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using meta_data::meta_data_gen::meta_data;

    SUBCASE("transformer defaults and endpoint values") {
        std::array<TransformerInput, 1> const transformers{{{.id = 80,
                                                             .from_node = 1,
                                                             .to_node = 2,
                                                             .from_status = 1,
                                                             .to_status = 1,
                                                             .u1 = 10e3,
                                                             .u2 = 10e3,
                                                             .sn = 100.0,
                                                             .uk = 0.04,
                                                             .pk = 4.0,
                                                             .i0 = 0.01,
                                                             .p0 = 0.5,
                                                             .winding_from = WindingType::wye,
                                                             .winding_to = WindingType::wye,
                                                             .clock = 0,
                                                             .tap_side = BranchSide::from,
                                                             .tap_min = 1,
                                                             .tap_max = 2,
                                                             .tap_size = 0.0,
                                                             .uk_max = 0.0,
                                                             .pk_min = 5.0}}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("transformer", transformers.size(), transformers.size(), nullptr, transformers.data());

        auto const report =
            validate_input_dataset(input_dataset, {.calculation_type = CalculationType::power_flow,
                                                   .calculation_symmetry = CalculationSymmetry::symmetric});

        REQUIRE(report.scopes.size() == 1);
        auto const& issues = report.scopes.front().issues;
        CHECK(std::ranges::any_of(issues, [](ValidationIssue const& issue) {
            return issue.rule == RuleCode::not_in_inclusive_range &&
                   issue.fields == std::vector<std::string>{"tap_nom", "tap_min", "tap_max"} &&
                   issue.ids == std::vector<ID>{80};
        }));
        CHECK(std::ranges::any_of(issues, [](ValidationIssue const& issue) {
            return issue.rule == RuleCode::not_greater_or_equal &&
                   issue.fields == std::vector<std::string>{"uk_min", "pk_min", "uk", "pk", "sn"} &&
                   issue.ids == std::vector<ID>{80};
        }));
        CHECK(std::ranges::any_of(issues, [](ValidationIssue const& issue) {
            return issue.rule == RuleCode::not_between && issue.fields == std::vector<std::string>{"uk_max"} &&
                   issue.ids == std::vector<ID>{80};
        }));
    }

    SUBCASE("sensor rules") {
        std::array<SymPowerSensorInput, 1> const power_sensors{
            {{.id = 81, .measured_object = 1, .measured_terminal_type = MeasuredTerminalType::node}}};
        std::array<SymCurrentSensorInput, 1> const current_sensors{
            {{.id = 82, .measured_object = 1, .measured_terminal_type = MeasuredTerminalType::node}}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("sym_power_sensor", power_sensors.size(), power_sensors.size(), nullptr,
                                 power_sensors.data());
        input_dataset.add_buffer("sym_current_sensor", current_sensors.size(), current_sensors.size(), nullptr,
                                 current_sensors.data());

        auto const report =
            validate_input_dataset(input_dataset, {.calculation_type = CalculationType::state_estimation,
                                                   .calculation_symmetry = CalculationSymmetry::symmetric});

        REQUIRE(report.scopes.size() == 1);
        auto const& issues = report.scopes.front().issues;
        CHECK(std::ranges::any_of(issues, [](ValidationIssue const& issue) {
            return issue.rule == RuleCode::missing_value &&
                   issue.fields == std::vector<std::string>{"power_sigma", "p_sigma", "q_sigma"} &&
                   issue.ids == std::vector<ID>{81};
        }));
        CHECK(std::ranges::any_of(issues, [](ValidationIssue const& issue) {
            return issue.rule == RuleCode::unsupported_measured_terminal_type &&
                   issue.fields == std::vector<std::string>{"measured_terminal_type"} &&
                   issue.ids == std::vector<ID>{82};
        }));
    }

    SUBCASE("regulator uniqueness and associated control side") {
        std::array<TransformerInput, 1> const transformers{{{.id = 90}}};
        std::array<VoltageRegulatorInput, 2> const voltage_regulators{
            {{.id = 91, .regulated_object = 100}, {.id = 92, .regulated_object = 100}}};
        std::array<TransformerTapRegulatorInput, 2> const tap_regulators{
            {{.id = 93, .regulated_object = 90, .control_side = ControlSide::side_3},
             {.id = 94, .regulated_object = 90, .control_side = ControlSide::side_3}}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("transformer", transformers.size(), transformers.size(), nullptr, transformers.data());
        input_dataset.add_buffer("voltage_regulator", voltage_regulators.size(), voltage_regulators.size(), nullptr,
                                 voltage_regulators.data());
        input_dataset.add_buffer("transformer_tap_regulator", tap_regulators.size(), tap_regulators.size(), nullptr,
                                 tap_regulators.data());

        auto const report =
            validate_input_dataset(input_dataset, {.calculation_type = CalculationType::power_flow,
                                                   .calculation_symmetry = CalculationSymmetry::symmetric});

        REQUIRE(report.scopes.size() == 1);
        auto const& issues = report.scopes.front().issues;
        CHECK(std::ranges::any_of(issues, [](ValidationIssue const& issue) {
            return issue.component == "voltage_regulator" && issue.rule == RuleCode::not_unique &&
                   issue.fields == std::vector<std::string>{"regulated_object"} && issue.ids == std::vector<ID>{91, 92};
        }));
        CHECK(std::ranges::any_of(issues, [](ValidationIssue const& issue) {
            return issue.component == "transformer_tap_regulator" && issue.rule == RuleCode::not_unique &&
                   issue.fields == std::vector<std::string>{"regulated_object"} && issue.ids == std::vector<ID>{93, 94};
        }));
        CHECK(std::ranges::any_of(issues, [](ValidationIssue const& issue) {
            return issue.rule == RuleCode::invalid_associated_enum_value &&
                   issue.fields == std::vector<std::string>{"control_side", "regulated_object"} &&
                   issue.ids == std::vector<ID>{93, 94};
        }));
    }
}

TEST_CASE("Batch validation reports invalid update scenario values") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using meta_data::meta_data_gen::meta_data;

    std::vector<LineInput> const lines{{.id = 10,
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
                                        .tan0 = 1.0}};
    std::array<NodeInput, 1> const nodes{{{.id = 1, .u_rated = 110.0}}};
    ConstDataset input_dataset{false, 1, "input", meta_data};
    input_dataset.add_buffer("node", nodes.size(), nodes.size(), nullptr, nodes.data());
    input_dataset.add_buffer("line", lines.size(), lines.size(), nullptr, lines.data());

    std::vector<BranchUpdate> const updates{
        {.id = 10, .from_status = na_IntS, .to_status = 1},
        {.id = 10, .from_status = 2, .to_status = na_IntS},
    };
    ConstDataset update_dataset{true, 2, "update", meta_data};
    update_dataset.add_buffer("line", 1, updates.size(), nullptr, updates.data());

    auto const report = validate_batch_data(input_dataset, update_dataset, {});

    CHECK(report.is_batch);
    CHECK_FALSE(report.valid());
    REQUIRE(report.scopes.size() == 1);

    CHECK(report.scopes.front().scenario == 1);
    REQUIRE(report.scopes.front().issues.size() == 1);
    CHECK(report.scopes.front().issues.front().rule == RuleCode::not_boolean);
    CHECK(report.scopes.front().issues.front().component == "line");
    CHECK(report.scopes.front().issues.front().fields == std::vector<std::string>{"from_status"});
    CHECK(report.scopes.front().issues.front().ids == std::vector<ID>{10});
}

TEST_CASE("Batch validation reports focused transformer and source update rules") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using meta_data::meta_data_gen::meta_data;

    std::array<TransformerInput, 1> const transformers{
        {{.id = 20, .tap_pos = 2, .tap_min = 1, .tap_max = 3, .tap_nom = 2}}};
    std::array<SourceInput, 1> const sources{{{.id = 21, .sk = 1.0}}};
    std::array<TransformerUpdate, 1> const transformer_updates{{{.id = 20, .tap_pos = 4}}};
    std::array<SourceUpdate, 1> const source_updates{{{.id = 21, .sk = std::numeric_limits<double>::infinity()}}};
    ConstDataset input_dataset{false, 1, "input", meta_data};
    input_dataset.add_buffer("transformer", transformers.size(), transformers.size(), nullptr, transformers.data());
    input_dataset.add_buffer("source", sources.size(), sources.size(), nullptr, sources.data());
    ConstDataset update_dataset{true, 1, "update", meta_data};
    update_dataset.add_buffer("transformer", transformer_updates.size(), transformer_updates.size(), nullptr,
                              transformer_updates.data());
    update_dataset.add_buffer("source", source_updates.size(), source_updates.size(), nullptr, source_updates.data());

    auto const report = validate_batch_data(
        input_dataset, update_dataset,
        {.calculation_type = CalculationType::short_circuit, .calculation_symmetry = CalculationSymmetry::symmetric});

    auto const scenario =
        std::ranges::find_if(report.scopes, [](ValidationScope const& scope) { return scope.scenario == 0; });
    REQUIRE(scenario != report.scopes.end());
    CHECK(std::ranges::any_of(scenario->issues, [](ValidationIssue const& issue) {
        return issue.rule == RuleCode::not_in_inclusive_range &&
               issue.fields == std::vector<std::string>{"tap_pos", "tap_min", "tap_max", "tap_nom"} &&
               issue.ids == std::vector<ID>{20};
    }));
    CHECK(std::ranges::any_of(scenario->issues, [](ValidationIssue const& issue) {
        return issue.rule == RuleCode::infinity && issue.fields == std::vector<std::string>{"sk"} &&
               issue.ids == std::vector<ID>{21};
    }));
}

TEST_CASE("Batch validation retains immutable specialized input findings") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using meta_data::meta_data_gen::meta_data;

    SUBCASE("mixed power and current sensor measurements") {
        std::array<SymPowerSensorInput, 1> const power_sensors{
            {{.id = 50, .measured_object = 10, .measured_terminal_type = MeasuredTerminalType::branch_from}}};
        std::array<SymCurrentSensorInput, 1> const current_sensors{
            {{.id = 51, .measured_object = 10, .measured_terminal_type = MeasuredTerminalType::branch_from}}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("sym_power_sensor", power_sensors.size(), power_sensors.size(), nullptr,
                                 power_sensors.data());
        input_dataset.add_buffer("sym_current_sensor", current_sensors.size(), current_sensors.size(), nullptr,
                                 current_sensors.data());

        std::array<SymPowerSensorUpdate, 1> const updates{{{.id = 50}}};
        ConstDataset update_dataset{true, 1, "update", meta_data};
        update_dataset.add_buffer("sym_power_sensor", updates.size(), updates.size(), nullptr, updates.data());

        auto const report = validate_batch_data(input_dataset, update_dataset,
                                                {.calculation_type = CalculationType::state_estimation,
                                                 .calculation_symmetry = CalculationSymmetry::symmetric});

        CHECK_FALSE(report.valid());
        REQUIRE_FALSE(report.scopes.empty());
        CHECK(report.scopes.front().scenario == na_Idx);
        CHECK(std::ranges::any_of(report.scopes.front().issues, [](ValidationIssue const& issue) {
            return issue.rule == RuleCode::mixed_power_current_sensor;
        }));
    }

    SUBCASE("current angle measurement type consistency") {
        std::array<SymCurrentSensorInput, 2> const sensors{
            {{.id = 60,
              .measured_object = 10,
              .measured_terminal_type = MeasuredTerminalType::branch_from,
              .angle_measurement_type = AngleMeasurementType::local_angle},
             {.id = 61,
              .measured_object = 10,
              .measured_terminal_type = MeasuredTerminalType::branch_from,
              .angle_measurement_type = AngleMeasurementType::global_angle}}};
        std::array<SymVoltageSensorInput, 1> const voltage_sensors{
            {{.id = 62, .measured_object = 1, .u_angle_measured = 0.0}}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("sym_current_sensor", sensors.size(), sensors.size(), nullptr, sensors.data());
        input_dataset.add_buffer("sym_voltage_sensor", voltage_sensors.size(), voltage_sensors.size(), nullptr,
                                 voltage_sensors.data());

        std::array<SymCurrentSensorUpdate, 1> const updates{{{.id = 60}}};
        ConstDataset update_dataset{true, 1, "update", meta_data};
        update_dataset.add_buffer("sym_current_sensor", updates.size(), updates.size(), nullptr, updates.data());

        auto const report = validate_batch_data(input_dataset, update_dataset,
                                                {.calculation_type = CalculationType::state_estimation,
                                                 .calculation_symmetry = CalculationSymmetry::symmetric});

        CHECK_FALSE(report.valid());
        REQUIRE_FALSE(report.scopes.empty());
        CHECK(report.scopes.front().scenario == na_Idx);
        CHECK(std::ranges::any_of(report.scopes.front().issues, [](ValidationIssue const& issue) {
            return issue.rule == RuleCode::mixed_current_angle_measurement_type;
        }));
    }

    SUBCASE("voltage regulator target type") {
        std::array<LoadGenInput<symmetric_t>, 1> const loads{{{.id = 70, .node = 1, .type = LoadGenType::const_i}}};
        std::array<VoltageRegulatorInput, 1> const regulators{{{.id = 71, .regulated_object = 70}}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("sym_load", loads.size(), loads.size(), nullptr, loads.data());
        input_dataset.add_buffer("voltage_regulator", regulators.size(), regulators.size(), nullptr, regulators.data());

        std::array<VoltageRegulatorUpdate, 1> const updates{{{.id = 71}}};
        ConstDataset update_dataset{true, 1, "update", meta_data};
        update_dataset.add_buffer("voltage_regulator", updates.size(), updates.size(), nullptr, updates.data());

        auto const report = validate_batch_data(
            input_dataset, update_dataset,
            {.calculation_type = CalculationType::power_flow, .calculation_symmetry = CalculationSymmetry::symmetric});

        CHECK_FALSE(report.valid());
        REQUIRE_FALSE(report.scopes.empty());
        CHECK(report.scopes.front().scenario == na_Idx);
        CHECK(std::ranges::any_of(report.scopes.front().issues, [](ValidationIssue const& issue) {
            return issue.rule == RuleCode::invalid_voltage_regulation &&
                   issue.fields == std::vector<std::string>{"regulated_object"};
        }));
    }
}

TEST_CASE("Batch validation retains non-updateable transformer clock findings") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using meta_data::meta_data_gen::meta_data;

    std::array<TransformerInput, 1> const transformers{
        {{.id = 30, .winding_from = WindingType::wye, .winding_to = WindingType::wye_n, .clock = 1}}};
    std::array<ThreeWindingTransformerInput, 1> const three_winding_transformers{{{.id = 31,
                                                                                   .winding_1 = WindingType::wye,
                                                                                   .winding_2 = WindingType::wye_n,
                                                                                   .winding_3 = WindingType::wye,
                                                                                   .clock_12 = 1,
                                                                                   .clock_13 = 0}}};
    ConstDataset input_dataset{false, 1, "input", meta_data};
    input_dataset.add_buffer("transformer", transformers.size(), transformers.size(), nullptr, transformers.data());
    input_dataset.add_buffer("three_winding_transformer", three_winding_transformers.size(),
                             three_winding_transformers.size(), nullptr, three_winding_transformers.data());

    std::array<TransformerUpdate, 1> const transformer_updates{{{.id = 30}}};
    std::array<ThreeWindingTransformerUpdate, 1> const three_winding_updates{{{.id = 31}}};
    ConstDataset update_dataset{true, 1, "update", meta_data};
    update_dataset.add_buffer("transformer", transformer_updates.size(), transformer_updates.size(), nullptr,
                              transformer_updates.data());
    update_dataset.add_buffer("three_winding_transformer", three_winding_updates.size(), three_winding_updates.size(),
                              nullptr, three_winding_updates.data());

    auto const report = validate_batch_data(input_dataset, update_dataset, {});

    CHECK_FALSE(report.valid());
    REQUIRE_FALSE(report.scopes.empty());
    CHECK(report.scopes.front().scenario == na_Idx);
    CHECK(std::ranges::any_of(report.scopes.front().issues, [](ValidationIssue const& issue) {
        return issue.fields == std::vector<std::string>{"clock", "winding_from", "winding_to"};
    }));
    CHECK(std::ranges::any_of(report.scopes.front().issues, [](ValidationIssue const& issue) {
        return issue.fields == std::vector<std::string>{"clock_12", "winding_1", "winding_2"};
    }));
}

TEST_CASE("Batch validation reports effective multi-field values") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using meta_data::meta_data_gen::meta_data;

    std::vector<SymPowerSensorInput> const sensors{{.id = 20,
                                                    .measured_object = 1,
                                                    .measured_terminal_type = MeasuredTerminalType::node,
                                                    .power_sigma = 1.0,
                                                    .p_measured = 1.0,
                                                    .q_measured = 2.0,
                                                    .p_sigma = power_grid_model::nan,
                                                    .q_sigma = power_grid_model::nan}};
    std::vector<SymPowerSensorUpdate> const updates{
        {.id = 20, .power_sigma = power_grid_model::nan, .p_sigma = 0.5, .q_sigma = power_grid_model::nan}};
    ConstDataset input_dataset{false, 1, "input", meta_data};
    input_dataset.add_buffer("sym_power_sensor", sensors.size(), sensors.size(), nullptr, sensors.data());
    ConstDataset update_dataset{true, 1, "update", meta_data};
    update_dataset.add_buffer("sym_power_sensor", updates.size(), updates.size(), nullptr, updates.data());

    auto const report = validate_batch_data(input_dataset, update_dataset,
                                            {.calculation_type = CalculationType::state_estimation,
                                             .calculation_symmetry = CalculationSymmetry::symmetric});

    CHECK_FALSE(report.valid());
    auto const scenario =
        std::ranges::find_if(report.scopes, [](ValidationScope const& scope) { return scope.scenario == 0; });
    REQUIRE(scenario != report.scopes.end());
    auto const& issues = scenario->issues;
    auto const issue = std::ranges::find_if(
        issues, [](ValidationIssue const& value) { return value.rule == RuleCode::pq_sigma_pair; });
    REQUIRE(issue != issues.end());
    CHECK(issue->ids == std::vector<ID>{20});
}

TEST_CASE("Batch validation merges partial asymmetric multi-field updates") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using meta_data::meta_data_gen::meta_data;

    std::vector<AsymPowerSensorInput> const sensors{{.id = 21,
                                                     .measured_object = 1,
                                                     .measured_terminal_type = MeasuredTerminalType::node,
                                                     .power_sigma = 1.0,
                                                     .p_measured = RealValue<asymmetric_t>{1.0},
                                                     .q_measured = RealValue<asymmetric_t>{2.0},
                                                     .p_sigma = RealValue<asymmetric_t>{1.0, 2.0, 3.0},
                                                     .q_sigma = RealValue<asymmetric_t>{4.0, 5.0, 6.0}}};
    std::vector<AsymPowerSensorUpdate> const updates{
        {.id = 21,
         .power_sigma = power_grid_model::nan,
         .p_sigma = RealValue<asymmetric_t>{0.5, power_grid_model::nan, power_grid_model::nan},
         .q_sigma = RealValue<asymmetric_t>{power_grid_model::nan}}};
    ConstDataset input_dataset{false, 1, "input", meta_data};
    input_dataset.add_buffer("asym_power_sensor", sensors.size(), sensors.size(), nullptr, sensors.data());
    ConstDataset update_dataset{true, 1, "update", meta_data};
    update_dataset.add_buffer("asym_power_sensor", updates.size(), updates.size(), nullptr, updates.data());

    auto const report = validate_batch_data(input_dataset, update_dataset,
                                            {.calculation_type = CalculationType::state_estimation,
                                             .calculation_symmetry = CalculationSymmetry::asymmetric});

    CHECK_FALSE(report.valid());
    CHECK(std::ranges::none_of(report.scopes, [](ValidationScope const& scope) { return scope.scenario == 0; }));
}

TEST_CASE("Batch validation reports effective dynamic comparisons") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using meta_data::meta_data_gen::meta_data;

    std::vector<VoltageRegulatorInput> const regulators{
        {.id = 40, .regulated_object = 1, .status = 1, .u_ref = 1.0, .q_min = 2.0, .q_max = 3.0}};
    std::vector<VoltageRegulatorUpdate> const updates{{.id = 40, .q_min = 4.0, .q_max = 3.0},
                                                      {.id = 40, .q_min = 1.0, .q_max = 3.0}};
    ConstDataset input_dataset{false, 1, "input", meta_data};
    input_dataset.add_buffer("voltage_regulator", regulators.size(), regulators.size(), nullptr, regulators.data());
    ConstDataset update_dataset{true, 2, "update", meta_data};
    update_dataset.add_buffer("voltage_regulator", 1, updates.size(), nullptr, updates.data());

    auto const report = validate_batch_data(
        input_dataset, update_dataset,
        {.calculation_type = CalculationType::power_flow, .calculation_symmetry = CalculationSymmetry::symmetric});

    CHECK_FALSE(report.valid());
    auto const scenario =
        std::ranges::find_if(report.scopes, [](ValidationScope const& scope) { return scope.scenario == 0; });
    REQUIRE(scenario != report.scopes.end());
    auto const issue = std::ranges::find_if(
        scenario->issues, [](ValidationIssue const& value) { return value.rule == RuleCode::not_greater_or_equal; });
    REQUIRE(issue != scenario->issues.end());
    CHECK(issue->fields == std::vector<std::string>{"q_max", "q_min"});
    CHECK(issue->reference.empty());
}

TEST_CASE("Batch validation updates specialized effective values") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using meta_data::meta_data_gen::meta_data;

    SUBCASE("voltage angle update can satisfy a global current measurement") {
        std::vector<SymVoltageSensorInput> const voltage_sensors{{.id = 80,
                                                                  .measured_object = 1,
                                                                  .u_sigma = 1.0,
                                                                  .u_measured = 1.0,
                                                                  .u_angle_measured = power_grid_model::nan}};
        std::vector<SymCurrentSensorInput> const current_sensors{
            {.id = 81,
             .measured_object = 10,
             .measured_terminal_type = MeasuredTerminalType::branch_from,
             .angle_measurement_type = AngleMeasurementType::global_angle,
             .i_sigma = 1.0,
             .i_angle_sigma = 1.0,
             .i_measured = 1.0,
             .i_angle_measured = 0.0}};
        std::vector<SymVoltageSensorUpdate> const updates{
            {.id = 80, .u_sigma = power_grid_model::nan, .u_measured = power_grid_model::nan, .u_angle_measured = 0.0}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("sym_voltage_sensor", voltage_sensors.size(), voltage_sensors.size(), nullptr,
                                 voltage_sensors.data());
        input_dataset.add_buffer("sym_current_sensor", current_sensors.size(), current_sensors.size(), nullptr,
                                 current_sensors.data());
        ConstDataset update_dataset{true, 1, "update", meta_data};
        update_dataset.add_buffer("sym_voltage_sensor", updates.size(), updates.size(), nullptr, updates.data());

        auto const report = validate_batch_data(input_dataset, update_dataset,
                                                {.calculation_type = CalculationType::state_estimation,
                                                 .calculation_symmetry = CalculationSymmetry::symmetric});

        CHECK_FALSE(report.valid());
        CHECK(std::ranges::none_of(report.scopes, [](ValidationScope const& scope) { return scope.scenario == 0; }));
    }

    SUBCASE("regulator u_ref update can introduce a node conflict") {
        std::vector<LoadGenInput<symmetric_t>> const loads{
            {.id = 90, .node = 1, .status = 1, .type = LoadGenType::const_pq, .p_specified = 0.0, .q_specified = 0.0},
            {.id = 91, .node = 1, .status = 1, .type = LoadGenType::const_pq, .p_specified = 0.0, .q_specified = 0.0}};
        std::vector<VoltageRegulatorInput> const regulators{
            {.id = 92, .regulated_object = 90, .status = 1, .u_ref = 1.0, .q_min = -1.0, .q_max = 1.0},
            {.id = 93, .regulated_object = 91, .status = 1, .u_ref = 1.0, .q_min = -1.0, .q_max = 1.0}};
        std::vector<VoltageRegulatorUpdate> const updates{{.id = 93, .u_ref = 1.1}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("sym_load", loads.size(), loads.size(), nullptr, loads.data());
        input_dataset.add_buffer("voltage_regulator", regulators.size(), regulators.size(), nullptr, regulators.data());
        ConstDataset update_dataset{true, 1, "update", meta_data};
        update_dataset.add_buffer("voltage_regulator", updates.size(), updates.size(), nullptr, updates.data());

        auto const report = validate_batch_data(
            input_dataset, update_dataset,
            {.calculation_type = CalculationType::power_flow, .calculation_symmetry = CalculationSymmetry::symmetric});

        auto const scenario =
            std::ranges::find_if(report.scopes, [](ValidationScope const& scope) { return scope.scenario == 0; });
        REQUIRE(scenario != report.scopes.end());
        auto const issue = std::ranges::find_if(scenario->issues, [](ValidationIssue const& value) {
            return value.rule == RuleCode::invalid_voltage_regulation &&
                   value.fields == std::vector<std::string>{"u_ref"};
        });
        REQUIRE(issue != scenario->issues.end());
        CHECK(issue->ids == std::vector<ID>{92, 93});
    }

    SUBCASE("fault type and phase updates are validated together") {
        std::vector<FaultInput> const faults{{.id = 94,
                                              .status = 1,
                                              .fault_type = FaultType::three_phase,
                                              .fault_phase = FaultPhase::abc,
                                              .fault_object = 1,
                                              .r_f = 0.0,
                                              .x_f = 0.0}};
        std::vector<FaultUpdate> const updates{{.id = 94, .fault_phase = FaultPhase::a}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("fault", faults.size(), faults.size(), nullptr, faults.data());
        ConstDataset update_dataset{true, 1, "update", meta_data};
        update_dataset.add_buffer("fault", updates.size(), updates.size(), nullptr, updates.data());

        auto const report = validate_batch_data(input_dataset, update_dataset,
                                                {.calculation_type = CalculationType::short_circuit,
                                                 .calculation_symmetry = CalculationSymmetry::symmetric});

        auto const scenario =
            std::ranges::find_if(report.scopes, [](ValidationScope const& scope) { return scope.scenario == 0; });
        REQUIRE(scenario != report.scopes.end());
        CHECK(std::ranges::any_of(scenario->issues, [](ValidationIssue const& value) {
            return value.rule == RuleCode::fault_phase && value.ids == std::vector<ID>{94};
        }));
    }
}
