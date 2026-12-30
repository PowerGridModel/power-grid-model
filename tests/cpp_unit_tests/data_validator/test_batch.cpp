// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include "validation_test_utils.hpp"

#include <power_grid_model/validation/batch.hpp>

#include <power_grid_model/auxiliary/dataset.hpp>
#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/enum.hpp>
#include <power_grid_model/common/exception.hpp>
#include <power_grid_model/common/typing.hpp>
#include <power_grid_model/validation/context.hpp>
#include <power_grid_model/validation/issues.hpp>
#include <power_grid_model/validation/options.hpp>
#include <power_grid_model/validation/registry.hpp>
#include <power_grid_model/validation/rule_adapters.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {
using namespace power_grid_model;
using namespace power_grid_model::validation;
using namespace power_grid_model::validation::detail;
using namespace test;

ValidationContext make_batch_scan_context(ConstDataset const& input, ConstDataset const& update) {
    ValidationContext context{.input = input, .update = update};
    Issues issues;
    check_input_ids(context, issues);
    REQUIRE(issues.empty());
    return context;
}
} // namespace

TEST_CASE("Batch update scanning") {
    SUBCASE("intersects updated IDs across scenarios") {
        std::array const rows{TestInput{.id = 3, .value = -1.0}, TestInput{.id = 4, .value = -2.0}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());

        std::array const updates{TestUpdate{.id = 3, .value = 1.0}, TestUpdate{.id = 4, .value = 1.0},
                                 TestUpdate{.id = 3, .value = 2.0}, TestUpdate{.id = 4}};
        auto update = make_empty_dataset(true, "update", 2);
        update.add_buffer(TestComponent::name, 2, updates.size(), nullptr, updates.data());

        auto const context = make_batch_scan_context(input, update);
        std::vector<Issues> batch_issues(narrow_cast<std::size_t>(update.batch_size()));
        auto const always_updated_ids = scan_batch_updates(context, batch_issues);

        CHECK(always_updated_ids.at(TestComponent::name).at(TestInput::value_name) == std::unordered_set<ID>{3});
        CHECK(std::ranges::all_of(batch_issues, &Issues::empty));
    }

    SUBCASE("uses positional IDs for columnar updates") {
        std::array const rows{TestInput{.id = 3, .value = -1.0}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());

        std::array update_values{1.0, 2.0};
        auto update = make_empty_dataset(true, "update", update_values.size());
        update.add_buffer(TestComponent::name, 1, update_values.size(), nullptr, nullptr);
        update.add_attribute_buffer(TestComponent::name, TestUpdate::value_name, update_values.data());

        auto const context = make_batch_scan_context(input, update);
        std::vector<Issues> batch_issues(narrow_cast<std::size_t>(update.batch_size()));
        auto const always_updated_ids = scan_batch_updates(context, batch_issues);

        CHECK(always_updated_ids.at(TestComponent::name).at(TestInput::value_name) == std::unordered_set<ID>{3});
        CHECK(std::ranges::all_of(batch_issues, &Issues::empty));
    }

    SUBCASE("reports invalid positional ID mode") {
        std::array const rows{TestInput{.id = 3}, TestInput{.id = 4}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());

        std::array update_values{2.0};
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, update_values.size(), update_values.size(), nullptr, nullptr);
        update.add_attribute_buffer(TestComponent::name, TestUpdate::value_name, update_values.data());

        auto const context = make_batch_scan_context(input, update);
        std::vector<Issues> batch_issues(narrow_cast<std::size_t>(update.batch_size()));
        auto const always_updated_ids = scan_batch_updates(context, batch_issues);

        CHECK(always_updated_ids.at(TestComponent::name).at(TestInput::value_name).empty());
        REQUIRE(batch_issues.front().size() == 1);
        CHECK(batch_issues.front().front().rule == RuleCode::invalid_id_mode);
        CHECK(batch_issues.front().front().ids == std::vector<ID>{3, 4});
    }

    SUBCASE("tracks update fields independently") {
        std::array const rows{TestInput{.id = 3}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());

        std::array const updates{TestUpdate{.id = 3, .other = 1.0}, TestUpdate{.id = 3, .value = 1.0}};
        auto update = make_empty_dataset(true, "update", updates.size());
        update.add_buffer(TestComponent::name, 1, updates.size(), nullptr, updates.data());

        auto const context = make_batch_scan_context(input, update);
        std::vector<Issues> batch_issues(narrow_cast<std::size_t>(update.batch_size()));
        auto const always_updated_ids = scan_batch_updates(context, batch_issues);

        CHECK(always_updated_ids.at(TestComponent::name).at(TestInput::other_name).empty());
        CHECK(always_updated_ids.at(TestComponent::name).at(TestInput::value_name).empty());
        CHECK(std::ranges::all_of(batch_issues, &Issues::empty));
    }

    SUBCASE("reports update IDs absent from input") {
        std::array const rows{TestInput{.id = 3}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());

        std::array const updates{TestUpdate{.id = 99, .value = 2.0}};
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, updates.size(), updates.size(), nullptr, updates.data());

        auto const context = make_batch_scan_context(input, update);
        std::vector<Issues> batch_issues(narrow_cast<std::size_t>(update.batch_size()));
        scan_batch_updates(context, batch_issues);

        REQUIRE(batch_issues.front().size() == 1);
        CHECK(batch_issues.front().front().rule == RuleCode::id_not_in_dataset);
        CHECK(batch_issues.front().front().ids == std::vector<ID>{99});
    }
}

TEST_CASE("Always-updated input issue cleanup") {
    Issues issues;
    add_issue(issues, RuleCode::not_greater_than_zero, TestComponent::name, TestInput::value_name, {3, 4});
    add_issue(issues, RuleCode::not_greater_than_zero, TestComponent::name, TestInput::other_name, {3});
    add_issue(issues, RuleCode::infinity, TestComponent::name, TestInput::value_name, {3});
    ComponentFieldToIds const always_updated_ids{
        {std::string{TestComponent::name}, {{std::string{TestInput::value_name}, {3}}}}};

    remove_always_updated_input_issues(issues, always_updated_ids);

    REQUIRE(issues.size() == 2);
    CHECK(issues[0].ids == std::vector<ID>{4});
    CHECK(issues[1].ids == std::vector<ID>{3});
}

TEST_CASE("Batch validation orchestration") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using namespace power_grid_model::validation::detail;
    using namespace test;

    SUBCASE("run input and batch rules and emit scenario scope") {
        std::array<TestInput, 1> const rows{{{.id = 3, .value = 1.0}}};
        std::array<TestUpdate, 1> const update_rows{{{.id = 3, .value = 2.0}}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, update_rows.size(), update_rows.size(), nullptr, update_rows.data());
        std::vector<int> calls;
        RuleDefinition input_rule{
            .code = RuleCode::missing_value,
            .apply = [&calls](std::string_view, ValidationContext const&, Issues&, Idx) { calls.push_back(1); }};
        RuleDefinition batch_rule{
            .code = RuleCode::not_boolean,
            .apply = [&calls](std::string_view component_name, ValidationContext const& context, Issues& issues, Idx) {
                calls.push_back(2);
                CHECK(context.options.calculation_type == CalculationType::state_estimation);
                CHECK(context.options.calculation_symmetry == CalculationSymmetry::asymmetric);
                add_issue(issues, RuleCode::not_boolean, component_name, "status", {3});
            }};
        ValidationRegistry const registry{
            {.component = TestComponent::name, .input_rules = {input_rule}, .batch_rules = {batch_rule}}};

        auto const report = validate_batch_with_registry(input, update,
                                                         {.calculation_type = CalculationType::state_estimation,
                                                          .calculation_symmetry = CalculationSymmetry::asymmetric},
                                                         registry);

        CHECK(calls == std::vector<int>{1, 2});
        CHECK(report.is_batch);
        CHECK_FALSE(report.valid());
        REQUIRE(report.scopes.size() == 1);
        CHECK(report.scopes.front().scenario == 0);
        REQUIRE(report.scopes.front().issues.size() == 1);
        CHECK(report.scopes.front().issues.front().rule == RuleCode::not_boolean);
        CHECK(report.scopes.front().issues.front().ids == std::vector<ID>{3});
    }

    SUBCASE("reports bad input ids") {
        std::array<TestInput, 3> const rows{{{.id = 7}, {.id = 7}, {.id = 10}}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
        auto const update = make_empty_dataset(true, "update");

        ValidationRegistry const registry{{.component = TestComponent::name, .input_rules = {}, .batch_rules = {}}};

        auto const report = validate_batch_with_registry(input, update, {}, registry);

        CHECK(report.is_batch == true);
        REQUIRE(report.scopes.size() == 1);
        REQUIRE(report.scopes.front().issues.size() == 1);
        CHECK(report.scopes.front().issues.front().rule == RuleCode::not_unique);
        CHECK(report.scopes.front().issues.front().component == TestComponent::name);
        CHECK(report.scopes.front().issues.front().fields == std::vector<std::string>{TestInput::id_name});
        CHECK(report.scopes.front().issues.front().ids == std::vector<ID>{7});
    }

    SUBCASE("validate dataset types before running rules") {
        auto const input = make_empty_dataset(false, "input");
        auto const update = make_empty_dataset(false, "update");
        bool called = false;
        RuleDefinition rule{
            .code = RuleCode::not_boolean,
            .apply = [&called](std::string_view, ValidationContext const&, Issues&, Idx) { called = true; }};
        ValidationRegistry const registry{{.component = TestComponent::name, .input_rules = {}, .batch_rules = {rule}}};

        CHECK_THROWS_AS(validate_batch_with_registry(input, update, {}, registry), InvalidArguments);
        CHECK_FALSE(called);
    }

    SUBCASE("applies batch rules only for matching calculation options") {
        std::array<TestInput, 1> const rows{{{.id = 3, .value = 1.0}}};
        std::array<TestUpdate, 1> const update_rows{{{.id = 3, .value = 2.0}}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, update_rows.size(), update_rows.size(), nullptr, update_rows.data());

        for (auto const& [calculation_type, called] : std::array{
                 std::pair{CalculationType::state_estimation, false},
                 std::pair{CalculationType::power_flow, true},
             }) {
            CAPTURE(static_cast<int>(calculation_type));
            bool actual_called{};
            RuleDefinition const rule{
                .code = RuleCode::missing_value,
                .apply = [&actual_called](std::string_view, ValidationContext const&, Issues&,
                                          Idx) { actual_called = true; },
                .condition = ConditionalValidationType::only_power_flow,
            };
            ValidationRegistry const registry{
                {.component = TestComponent::name, .input_rules = {}, .batch_rules = {rule}}};

            CHECK_NOTHROW(
                validate_batch_with_registry(input, update, {.calculation_type = calculation_type}, registry));
            CHECK(actual_called == called);
        }
    }

    SUBCASE("reports issues only for failing scenarios in order") {
        std::array<TestInput, 1> const rows{{{.id = 3, .value = 1.0}}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());

        std::array<TestUpdate, 3> const update_rows{{{.id = 3, .value = 1.0}, {.id = 3, .value = 2.0}, {.id = 3}}};
        auto update = make_empty_dataset(true, "update", 3);
        update.add_buffer(TestComponent::name, 1, update_rows.size(), nullptr, update_rows.data());

        Idx call_count{};
        RuleDefinition batch_rule{.code = RuleCode::not_boolean,
                                  .apply = [&call_count](std::string_view component_name, ValidationContext const&,
                                                         Issues& issues, Idx scenario_idx) {
                                      ++call_count;
                                      if (scenario_idx == 1 || scenario_idx == 2) {
                                          add_issue(issues, RuleCode::not_boolean, component_name, "status", {3});
                                      }
                                  }};
        ValidationRegistry const registry{
            {.component = TestComponent::name, .input_rules = {}, .batch_rules = {batch_rule}}};

        auto const report = validate_batch_with_registry(input, update, {}, registry);

        CHECK(report.is_batch);
        CHECK(call_count == 3);
        CHECK_FALSE(report.valid());
        REQUIRE(report.scopes.size() == 2);

        CHECK(report.scopes[0].scenario == 1);
        REQUIRE(report.scopes[0].issues.size() == 1);
        CHECK(report.scopes[0].issues.front().ids == std::vector<ID>{3});

        CHECK(report.scopes[1].scenario == 2);
        REQUIRE(report.scopes[1].issues.size() == 1);
        CHECK(report.scopes[1].issues.front().ids == std::vector<ID>{3});
    }

    SUBCASE("reports base input id issues together with scenario scopes") {
        std::array<TestInput, 2> const rows{{{.id = 7, .value = 1.0}, {.id = 7, .value = 2.0}}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());

        std::array<TestUpdate, 2> const update_rows{{{.id = 7, .value = 1.0}, {.id = 7, .value = 2.0}}};
        auto update = make_empty_dataset(true, "update", 2);
        update.add_buffer(TestComponent::name, 1, update_rows.size(), nullptr, update_rows.data());

        Idx call_count{};
        RuleDefinition batch_rule{.code = RuleCode::not_boolean,
                                  .apply = [&call_count](std::string_view component_name, ValidationContext const&,
                                                         Issues& issues, Idx scenario_idx) {
                                      ++call_count;
                                      if (scenario_idx == 1) {
                                          add_issue(issues, RuleCode::not_boolean, component_name, "status", {7});
                                      }
                                  }};

        ValidationRegistry const registry{
            {.component = TestComponent::name, .input_rules = {}, .batch_rules = {batch_rule}}};

        auto const report = validate_batch_with_registry(input, update, {}, registry);

        CHECK(report.is_batch);
        CHECK(call_count == 2);
        CHECK_FALSE(report.valid());
        REQUIRE(report.scopes.size() == 2);

        CHECK(report.scopes[0].scenario == na_Idx);
        REQUIRE(report.scopes[0].issues.size() == 1);
        CHECK(report.scopes[0].issues.front().rule == RuleCode::not_unique);
        CHECK(report.scopes[0].issues.front().ids == std::vector<ID>{7});

        CHECK(report.scopes[1].scenario == 1);
        REQUIRE(report.scopes[1].issues.size() == 1);
        CHECK(report.scopes[1].issues.front().rule == RuleCode::not_boolean);
        CHECK(report.scopes[1].issues.front().ids == std::vector<ID>{7});
    }

    SUBCASE("batch size zero returns valid report without running rules") {
        std::array<TestInput, 2> const rows{{{.id = 7}, {.id = 7}}};
        auto input = make_empty_dataset(false, "input");

        input.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
        auto const update = make_empty_dataset(true, "update", 0);

        bool called = false;
        RuleDefinition batch_rule{
            .code = RuleCode::not_boolean,
            .apply = [&called](std::string_view, ValidationContext const&, Issues&, Idx) { called = true; }};

        ValidationRegistry const registry{
            {.component = TestComponent::name, .input_rules = {}, .batch_rules = {batch_rule}}};

        auto const report = validate_batch_with_registry(input, update, {}, registry);

        CHECK(report.is_batch);
        CHECK(report.valid());
        CHECK(report.scopes.empty());
        CHECK_FALSE(called);
    }

    SUBCASE("runs batch rules for columnar update without id column") {
        std::array<TestInput, 1> const rows{{{.id = 3, .value = 1.0}}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());

        std::array<double, 1> const update_values{-1.0};
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, update_values.size(), update_values.size(), nullptr, nullptr);
        update.add_attribute_buffer(TestComponent::name, TestUpdate::value_name, update_values.data());

        bool called = false;
        RuleDefinition batch_rule{.code = RuleCode::not_greater_than_zero,
                                  .apply = [&called](std::string_view component_name, ValidationContext const&,
                                                     Issues& issues, Idx scenario_idx) {
                                      called = true;
                                      CHECK(scenario_idx == 0);
                                      add_issue(issues, RuleCode::not_greater_than_zero, component_name,
                                                TestUpdate::value_name, {3});
                                  }};
        ValidationRegistry const registry{
            {.component = TestComponent::name, .input_rules = {}, .batch_rules = {batch_rule}}};

        auto const report = validate_batch_with_registry(input, update, {}, registry);

        CHECK(called);
        CHECK(report.is_batch);
        CHECK_FALSE(report.valid());
        REQUIRE(report.scopes.size() == 1);
        CHECK(report.scopes.front().scenario == 0);
        CHECK(report.scopes.front().issues.size() == 1);
        CHECK(report.scopes.front().issues.front().rule == RuleCode::not_greater_than_zero);
        CHECK(report.scopes.front().issues.front().fields == std::vector<std::string>{TestUpdate::value_name});
        CHECK(report.scopes.front().issues.front().ids.front() == Idx{3});
    }

    SUBCASE("skips components with empty batch rules") {
        std::array<TestInput, 1> const rows{{{.id = 3, .value = 1.0}}};
        std::array<TestInput, 1> const rows_2{{{.id = 4, .value = 1.0}}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
        input.add_buffer(TestComponent2::name, rows_2.size(), rows_2.size(), nullptr, rows_2.data());

        std::array<TestUpdate, 1> const update_rows{{{.id = 3, .value = 2.0}}};
        std::array<TestUpdate, 1> const update_rows_2{{{.id = 4, .value = 2.0}}};
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, update_rows.size(), update_rows.size(), nullptr, update_rows.data());
        update.add_buffer(TestComponent2::name, update_rows_2.size(), update_rows_2.size(), nullptr,
                          update_rows_2.data());

        std::vector<std::string_view> called_components;
        RuleDefinition batch_rule{.code = RuleCode::not_boolean,
                                  .apply = [&called_components](std::string_view component_name,
                                                                ValidationContext const&, Issues&,
                                                                Idx) { called_components.push_back(component_name); }};
        ValidationRegistry const registry{
            {.component = TestComponent::name, .input_rules = {}, .batch_rules = {}},
            {.component = TestComponent2::name, .input_rules = {}, .batch_rules = {batch_rule}}};

        auto const report = validate_batch_with_registry(input, update, {}, registry);

        CHECK(report.is_batch);
        CHECK(report.valid());
        CHECK(called_components == std::vector<std::string_view>{TestComponent2::name});
    }
}
