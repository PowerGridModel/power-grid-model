// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include <power_grid_model/validation/validation.hpp>

#include <power_grid_model/auxiliary/dataset.hpp>
#include <power_grid_model/auxiliary/input.hpp>
#include <power_grid_model/auxiliary/meta_data_gen.hpp>
#include <power_grid_model/auxiliary/update.hpp>
#include <power_grid_model/common/common.hpp>
#include <power_grid_model/validation/issues.hpp>
#include <power_grid_model/validation/options.hpp>
#include <power_grid_model/validation/rules.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <limits>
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

    SUBCASE("batch validation checks line status without node or r1 validation") {
        std::array<NodeInput, 1> const nodes{{{.id = 1, .u_rated = power_grid_model::nan}}};
        std::array<LineInput, 1> const lines{{{.id = 10,
                                               .from_node = 1,
                                               .to_node = 2,
                                               .from_status = 2,
                                               .to_status = 1,
                                               .r1 = std::numeric_limits<double>::infinity()}}};
        std::array<BranchUpdate, 1> const updates{{{.id = 10, .from_status = 0, .to_status = 1}}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("node", nodes.size(), nodes.size(), nullptr, nodes.data());
        input_dataset.add_buffer("line", lines.size(), lines.size(), nullptr, lines.data());
        ConstDataset update_dataset{true, 1, "update", meta_data};
        update_dataset.add_buffer("line", updates.size(), updates.size(), nullptr, updates.data());

        auto const report = validate_batch_data(input_dataset, update_dataset, {});

        CHECK(report.is_batch);
        CHECK(report.scopes.empty());
        CHECK(report.is_valid);
    }

    SUBCASE("input validation applies default registry rules with generated metadata") {
        std::vector<LinkInput> const links{{.id = 10, .from_node = 1, .to_node = 2, .from_status = 2, .to_status = 1}};
        ConstDataset input_dataset{false, 1, "input", meta_data};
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
        std::vector<std::string> references;
        for (auto const& issue : report.scopes.front().issues) {
            if (issue.rule == RuleCode::not_greater_or_equal) {
                references.push_back(issue.reference);
            }
        }
        std::ranges::sort(references);
        CHECK(references == std::vector<std::string>{"p0/sn", "pk/sn"});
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
        std::vector<std::string> references;
        for (auto const& issue : report.scopes.front().issues) {
            if (issue.rule == RuleCode::not_greater_or_equal) {
                references.push_back(issue.reference);
            }
        }
        std::ranges::sort(references);
        CHECK(references == std::vector<std::string>{"pk_12/sn_1", "pk_12/sn_2"});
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
        CHECK(issue->fields == std::vector<std::string>{"q_max"});
        CHECK(issue->reference == "q_min");
    }
}

TEST_CASE("Batch validation reports invalid update scenario values") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using meta_data::meta_data_gen::meta_data;

    std::vector<LineInput> const lines{
        {.id = 10, .from_node = 1, .to_node = 2, .from_status = 1, .to_status = 1, .r1 = 1.0}};
    ConstDataset input_dataset{false, 1, "input", meta_data};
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
    REQUIRE(report.scopes.size() == 1);
    auto const& issues = report.scopes.front().issues;
    auto const issue = std::ranges::find_if(
        issues, [](ValidationIssue const& value) { return value.rule == RuleCode::pq_sigma_pair; });
    REQUIRE(issue != issues.end());
    CHECK(issue->ids == std::vector<ID>{20});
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
    REQUIRE(report.scopes.size() == 1);
    CHECK(report.scopes.front().scenario == 0);
    auto const issue = std::ranges::find_if(report.scopes.front().issues, [](ValidationIssue const& value) {
        return value.rule == RuleCode::not_greater_or_equal;
    });
    REQUIRE(issue != report.scopes.front().issues.end());
    CHECK(issue->fields == std::vector<std::string>{"q_max"});
    CHECK(issue->reference == "q_min");
}
