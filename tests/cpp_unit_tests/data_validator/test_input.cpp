// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include "validation_test_utils.hpp"

#include <power_grid_model/validation/input.hpp>

#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/enum.hpp>
#include <power_grid_model/common/exception.hpp>
#include <power_grid_model/validation/context.hpp>
#include <power_grid_model/validation/issues.hpp>
#include <power_grid_model/validation/options.hpp>
#include <power_grid_model/validation/registry.hpp>
#ifndef NDEBUG
#include <power_grid_model/validation/rule_adapters.hpp>
#include <power_grid_model/validation/rules.hpp>
#endif

#include <doctest/doctest.h>

#include <array>
#include <string>
#include <string_view>
#ifndef NDEBUG
#include <tuple>
#endif
#include <vector>

TEST_CASE("Input validation orchestration") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using namespace power_grid_model::validation::detail;
    using namespace power_grid_model::validation::test;

    SUBCASE("runs injected input rules in declaration order") {
        std::array<TestInput, 1> const rows{{{.id = 7, .value = 1.0}}};
        auto dataset = make_empty_dataset(false, "input");
        dataset.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
        std::vector<int> calls;
        RuleDefinition first{.code = RuleCode::missing_value,
                             .apply = [&calls](std::string_view component_name, ValidationContext const& context,
                                               Issues& issues, Idx /*scenario_idx*/) {
                                 calls.push_back(1);
                                 CHECK_FALSE(context.options.calculation_symmetry.has_value());
                                 CHECK_FALSE(context.options.calculation_type.has_value());
                                 add_issue(issues, RuleCode::missing_value, component_name, TestInput::value_name, {7});
                             }};
        RuleDefinition second{
            .code = RuleCode::infinity,
            .apply = [&calls](std::string_view, ValidationContext const&, Issues&, Idx) { calls.push_back(2); }};
        RuleDefinition batch_rule{
            .code = RuleCode::not_boolean,
            .apply = [&calls](std::string_view, ValidationContext const&, Issues&, Idx) { calls.push_back(3); }};
        ValidationRegistry const registry{
            {.component = TestComponent::name, .input_rules = {first, second}, .batch_rules = {batch_rule}}};

        auto const report = validate_input_with_registry(dataset, {}, registry);

        CHECK(calls == std::vector<int>{1, 2});
        CHECK_FALSE(report.is_batch);
        REQUIRE(report.scopes.size() == 1);
        CHECK(report.scopes.front().scenario == na_Idx);
        REQUIRE(report.scopes.front().issues.size() == 1);
        CHECK(report.scopes.front().issues.front().ids == std::vector<ID>{7});
    }

    SUBCASE("reports bad input ids") {
        std::array<TestInput, 3> const rows{{{.id = 7}, {.id = 7}, {.id = 10}}};
        auto dataset = make_empty_dataset(false, "input");
        dataset.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());

        auto const report = power_grid_model::validation::detail::validate_input_with_registry(dataset, {}, {});

        CHECK(report.is_batch == false);
        REQUIRE(report.scopes.size() == 1);
        REQUIRE(report.scopes.front().issues.size() == 1);
        CHECK(report.scopes.front().issues.front().rule == RuleCode::not_unique);
        CHECK(report.scopes.front().issues.front().component == TestComponent::name);
        CHECK(report.scopes.front().issues.front().fields == std::vector<std::string>{TestInput::id_name});
        CHECK(report.scopes.front().issues.front().ids == std::vector<ID>{7});
    }

    SUBCASE("skips rules for absent components") {
        auto const dataset = make_empty_dataset(false, "input");
        bool called = false;
        RuleDefinition const rule{
            .code = RuleCode::missing_value,
            .apply = [&called](std::string_view, ValidationContext const&, Issues&, Idx) { called = true; }};
        ValidationRegistry const registry{{.component = TestComponent::name, .input_rules = {rule}, .batch_rules = {}}};

        auto const report = validate_input_with_registry(dataset, {}, registry);

        CHECK_FALSE(called);
        CHECK(report.valid());
    }

    SUBCASE("reports no scopes for an empty registry") {
        auto const dataset = make_empty_dataset(false, "input");
        auto const report = power_grid_model::validation::detail::validate_input_with_registry(
            dataset,
            {.calculation_type = CalculationType::state_estimation,
             .calculation_symmetry = CalculationSymmetry::asymmetric},
            {});

        CHECK(report.valid());
        CHECK_FALSE(report.is_batch);
        CHECK(report.scopes.empty());
    }

    SUBCASE("skips components without IDs") {
        // TODO(figueroa1395): Handle the case where the component has no IDs correctly
        std::array<double, 1> const values{power_grid_model::nan};
        auto dataset = make_empty_dataset(false, "input");
        dataset.add_buffer(TestComponent::name, values.size(), values.size(), nullptr, nullptr);
        dataset.add_attribute_buffer(TestComponent::name, TestInput::value_name, values.data());

        bool called = false;
        RuleDefinition const rule{
            .code = RuleCode::missing_value,
            .apply = [&called](std::string_view, ValidationContext const&, Issues&, Idx) { called = true; }};
        ValidationRegistry const registry{{.component = TestComponent::name, .input_rules = {rule}, .batch_rules = {}}};
        auto const report = validate_input_with_registry(dataset, {}, registry);

        CHECK_FALSE(called);
        CHECK(report.valid());
    }

    SUBCASE("applies rules only for matching calculation options") {
        using enum ConditionalValidationType;
        using enum CalculationType;
        using enum CalculationSymmetry;

        struct Case {
            ConditionalValidationType condition{always};
            DataValidatorOptions options;
            bool applied{};
        };
        std::array const cases{
            Case{.condition = always, .options = {}, .applied = true},
            Case{.condition = always,
                 .options = {.calculation_type = short_circuit, .calculation_symmetry = symmetric},
                 .applied = true},
            Case{.condition = only_asymmetric, .options = {}, .applied = true},
            Case{.condition = only_asymmetric, .options = {.calculation_symmetry = asymmetric}, .applied = true},
            Case{.condition = only_asymmetric, .options = {.calculation_symmetry = symmetric}, .applied = false},
            Case{.condition = only_power_flow, .options = {}, .applied = true},
            Case{.condition = only_power_flow, .options = {.calculation_type = power_flow}, .applied = true},
            Case{.condition = only_power_flow, .options = {.calculation_type = state_estimation}, .applied = false},
            Case{.condition = only_state_estimation, .options = {}, .applied = true},
            Case{
                .condition = only_state_estimation, .options = {.calculation_type = state_estimation}, .applied = true},
            Case{.condition = only_state_estimation, .options = {.calculation_type = short_circuit}, .applied = false},
            Case{.condition = only_short_circuit, .options = {}, .applied = true},
            Case{.condition = only_short_circuit, .options = {.calculation_type = short_circuit}, .applied = true},
            Case{.condition = only_short_circuit, .options = {.calculation_type = power_flow}, .applied = false},
        };

        std::array<TestInput, 1> const rows{{{.id = 41}}};
        auto dataset = make_empty_dataset(false, "input");
        dataset.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());

        for (auto const& [condition, options, applied] : cases) {
            CAPTURE(static_cast<int>(condition));
            bool called{};
            RuleDefinition const rule{
                .code = RuleCode::missing_value,
                .apply = [&called](std::string_view, ValidationContext const&, Issues&, Idx) { called = true; },
                .condition = condition,
            };
            ValidationRegistry const registry{
                {.component = TestComponent::name, .input_rules = {rule}, .batch_rules = {}}};

            CHECK_NOTHROW(validate_input_with_registry(dataset, options, registry));
            CHECK(called == applied);
        }
    }

    SUBCASE("validates dataset type before running rules") {
        auto const update = make_empty_dataset(false, "update");
        bool called = false;
        RuleDefinition rule{
            .code = RuleCode::missing_value,
            .apply = [&called](std::string_view, ValidationContext const&, Issues&, Idx) { called = true; }};
        ValidationRegistry const registry{{.component = "test", .input_rules = {rule}, .batch_rules = {}}};

        CHECK_THROWS_AS(validate_input_with_registry(update, {}, registry), InvalidArguments);
        CHECK_FALSE(called);
    }

#ifndef NDEBUG
    SUBCASE("rejects invalid registry metadata before running rules") {
        std::array<TestInput, 1> const rows{{{.id = 7, .value = 1.0}}};
        auto dataset = make_empty_dataset(false, "input");
        dataset.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());

        SUBCASE("incompatible rule CType") {
            auto const rule = make_input_rule(typed_field<double>(TestInput::id_name), rules::is_finite);
            ValidationRegistry const registry{
                {.component = TestComponent::name, .input_rules = {rule}, .batch_rules = {}}};

            CHECK_THROWS_AS(validate_input_with_registry(dataset, {}, registry), UnreachableHit);
        }

        SUBCASE("field CType differs from its declared type") {
            auto const rule = make_input_rule(
                std::tuple{typed_field<double>(TestInput::id_name), typed_field<double>(TestInput::value_name)},
                rules::not_both_zero);
            ValidationRegistry const registry{
                {.component = TestComponent::name, .input_rules = {rule}, .batch_rules = {}}};

            CHECK_THROWS_AS(validate_input_with_registry(dataset, {}, registry), UnreachableHit);
        }
    }
#endif
}
