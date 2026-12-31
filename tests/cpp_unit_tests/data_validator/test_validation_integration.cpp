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

    SUBCASE("batch validation runs final input sweep while skipping always-updated attributes") {
        std::array<NodeInput, 1> const nodes{{{.id = 1, .u_rated = power_grid_model::nan}}};
        std::array<LineInput, 1> const lines{{{.id = 10,
                                               .from_node = 1,
                                               .to_node = 2,
                                               .from_status = 2,
                                               .to_status = 1,
                                               .r1 = std::numeric_limits<double>::infinity(),
                                               .x1 = 1.0,
                                               .c1 = 0.0,
                                               .tan1 = 0.0,
                                               .r0 = 1.0,
                                               .x0 = 1.0,
                                               .c0 = 0.0,
                                               .tan0 = 0.0}}};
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
        REQUIRE(report.scopes.front().issues.size() == 2);

        auto const& node_issue = report.scopes.front().issues[0];
        CHECK(node_issue.rule == RuleCode::missing_value);
        CHECK(node_issue.component == "node");
        CHECK(node_issue.field == "u_rated");
        CHECK(node_issue.ids == std::vector<ID>{1});

        auto const& line_issue = report.scopes.front().issues[1];
        CHECK(line_issue.rule == RuleCode::infinity);
        CHECK(line_issue.component == "line");
        CHECK(line_issue.field == "r1");
        CHECK(line_issue.ids == std::vector<ID>{10});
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
        CHECK(from_status.field == "from_status");
        CHECK(from_status.ids == std::vector<ID>{10});
    }

    SUBCASE("Batch validation reports invalid update scenario values") {
        std::vector<LineInput> const lines{{.id = 10,
                                            .from_node = 1,
                                            .to_node = 2,
                                            .from_status = 1,
                                            .to_status = 1,
                                            .r1 = 1.0,
                                            .x1 = 1.0,
                                            .c1 = 0.0,
                                            .tan1 = 0.0,
                                            .r0 = 1.0,
                                            .x0 = 1.0,
                                            .c0 = 0.0,
                                            .tan0 = 0.0}};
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
        CHECK(report.scopes.front().issues.front().field == "from_status");
        CHECK(report.scopes.front().issues.front().ids == std::vector<ID>{10});
    }

    SUBCASE("partially updated attribute is still checked in final input sweep") {
        std::array<LineInput, 1> const lines{{{.id = 10,
                                               .from_node = 1,
                                               .to_node = 2,
                                               .from_status = 2,
                                               .to_status = 1,
                                               .r1 = 1.0,
                                               .x1 = 1.0,
                                               .c1 = 0.0,
                                               .tan1 = 0.0,
                                               .r0 = 1.0,
                                               .x0 = 1.0,
                                               .c0 = 0.0,
                                               .tan0 = 0.0}}};
        std::array<BranchUpdate, 2> const updates{{
            {.id = 10, .from_status = 0, .to_status = 1},
            {.id = 10, .from_status = na_IntS, .to_status = 1},
        }};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("line", lines.size(), lines.size(), nullptr, lines.data());
        ConstDataset update_dataset{true, 2, "update", meta_data};
        update_dataset.add_buffer("line", 1, updates.size(), nullptr, updates.data());

        auto const report = validate_batch_data(input_dataset, update_dataset, {});

        CHECK(report.is_batch);
        CHECK_FALSE(report.valid());
        REQUIRE(report.scopes.size() == 1);
        CHECK(report.scopes.front().scenario == na_Idx);
        REQUIRE(report.scopes.front().issues.size() == 1);
        CHECK(report.scopes.front().issues.front().rule == RuleCode::not_boolean);
        CHECK(report.scopes.front().issues.front().component == "line");
        CHECK(report.scopes.front().issues.front().field == "from_status");
        CHECK(report.scopes.front().issues.front().ids == std::vector<ID>{10});
    }

    SUBCASE("reports base input and failing scenario scopes in order") {
        std::array<NodeInput, 1> const nodes{{{.id = 1, .u_rated = 0.0}}};
        std::array<LineInput, 1> const lines{{{.id = 10,
                                               .from_node = 1,
                                               .to_node = 2,
                                               .from_status = 1,
                                               .to_status = 1,
                                               .r1 = 1.0,
                                               .x1 = 1.0,
                                               .c1 = 0.0,
                                               .tan1 = 0.0,
                                               .r0 = 1.0,
                                               .x0 = 1.0,
                                               .c0 = 0.0,
                                               .tan0 = 0.0}}};
        std::array<BranchUpdate, 2> const updates{{
            {.id = 10, .from_status = 1, .to_status = 1},
            {.id = 10, .from_status = 2, .to_status = 1},
        }};
        ConstDataset input_dataset{false, 1, "input", meta_data};
        input_dataset.add_buffer("node", nodes.size(), nodes.size(), nullptr, nodes.data());
        input_dataset.add_buffer("line", lines.size(), lines.size(), nullptr, lines.data());
        ConstDataset update_dataset{true, 2, "update", meta_data};
        update_dataset.add_buffer("line", 1, updates.size(), nullptr, updates.data());

        auto const report = validate_batch_data(input_dataset, update_dataset, {});

        CHECK(report.is_batch);
        CHECK_FALSE(report.valid());
        REQUIRE(report.scopes.size() == 2);

        CHECK(report.scopes[0].scenario == na_Idx);
        REQUIRE(report.scopes[0].issues.size() == 1);
        CHECK(report.scopes[0].issues.front().rule == RuleCode::not_greater_than_zero);
        CHECK(report.scopes[0].issues.front().component == "node");
        CHECK(report.scopes[0].issues.front().field == "u_rated");
        CHECK(report.scopes[0].issues.front().ids == std::vector<ID>{1});

        CHECK(report.scopes[1].scenario == 1);
        REQUIRE(report.scopes[1].issues.size() == 1);
        CHECK(report.scopes[1].issues.front().rule == RuleCode::not_boolean);
        CHECK(report.scopes[1].issues.front().component == "line");
        CHECK(report.scopes[1].issues.front().field == "from_status");
        CHECK(report.scopes[1].issues.front().ids == std::vector<ID>{10});
    }
}
