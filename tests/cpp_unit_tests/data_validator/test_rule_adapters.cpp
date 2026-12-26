// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include "validation_test_utils.hpp"

#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/enum.hpp>
#include <power_grid_model/validation/batch.hpp>
#include <power_grid_model/validation/context.hpp>
#include <power_grid_model/validation/input.hpp>
#include <power_grid_model/validation/issues.hpp>
#include <power_grid_model/validation/options.hpp>
#include <power_grid_model/validation/rule_adapters.hpp>
#include <power_grid_model/validation/rules.hpp>
#include <power_grid_model/validation/specialized_rules.hpp>

#include <doctest/doctest.h>

#include <array>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace power_grid_model;
using namespace power_grid_model::validation;
using namespace test;
using test::make_empty_dataset;
using test::TestComponent;
using test::TestComponent2;
using test::TestInput;

struct OrderedRule {
    static constexpr RuleCode code{RuleCode::multi_field_validation};

    bool operator()(ID id, double value) const { return id == 44 && value == 2.0; }
};

} // namespace

TEST_CASE("Unary rule adapter behavior for input data") {
    SUBCASE("maps one field to an issue") {
        auto const rule = make_input_rule(typed_field<decltype(TestInput::value)>("value"), mock_is_nan);
        CHECK(rule.code == RuleCode::missing_value);

        SUBCASE("row data") {
            std::array<TestInput, 2> const rows{{{.id = 41, .value = power_grid_model::nan}, {.id = 42, .value = 1.0}}};
            auto dataset = make_empty_dataset(false, "input");
            dataset.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
            ValidationContext context{.input = dataset};
            Issues issues;

            rule.apply(TestComponent::name, context, issues, na_Idx);

            REQUIRE(issues.size() == 1);
            CHECK(issues.front().component == TestComponent::name);
            CHECK(issues.front().fields == std::vector<std::string>{TestInput::value_name});
            CHECK(issues.front().ids == std::vector<ID>{41});
        }

        SUBCASE("columnar data") {
            std::array<ID, 2> const ids{41, 42};
            std::array<double, 2> const values{power_grid_model::nan, 1.0};
            auto dataset = make_empty_dataset(false, "input");
            dataset.add_buffer(TestComponent::name, ids.size(), ids.size(), nullptr, nullptr);
            dataset.add_attribute_buffer(TestComponent::name, TestInput::id_name, ids.data());
            dataset.add_attribute_buffer(TestComponent::name, TestInput::value_name, values.data());
            ValidationContext context{.input = dataset};
            Issues issues;

            rule.apply(TestComponent::name, context, issues, na_Idx);

            REQUIRE(issues.size() == 1);
            CHECK(issues.front().ids == std::vector<ID>{41});
        }

        SUBCASE("missing column defaults to the field's missing value") {
            std::array<ID, 1> const ids{41};
            auto dataset = make_empty_dataset(false, "input");
            dataset.add_buffer(TestComponent::name, ids.size(), ids.size(), nullptr, nullptr);
            dataset.add_attribute_buffer(TestComponent::name, TestInput::id_name, ids.data());
            ValidationContext context{.input = dataset};
            Issues issues;

            rule.apply(TestComponent::name, context, issues, na_Idx);

            REQUIRE(issues.size() == 1);
            CHECK(issues.front().ids == std::vector<ID>{41});
        }
    }

    SUBCASE("conditional rules are only applied for applicable calculation options") {
        using enum ConditionalValidationType;
        using enum CalculationType;
        using enum CalculationSymmetry;

        struct Case {
            ConditionalValidationType condition{always};
            DataValidatorOptions options;
            bool applied{false};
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

        std::array<TestInput, 1> const rows{{{.id = 41, .value = power_grid_model::nan}}};
        auto dataset = make_empty_dataset(false, "input");
        dataset.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());

        for (auto const& [condition, options, applied] : cases) {
            CAPTURE(static_cast<int>(condition));
            auto const rule = make_input_rule(typed_field<decltype(TestInput::value)>("value"), mock_is_nan, condition);
            ValidationRegistry const registry{
                {.component = TestComponent::name, .input_rules = {rule}, .batch_rules = {}}};

            auto const report = validation::detail::validate_input_with_registry(dataset, options, registry);

            CHECK(report.valid() != applied);
        }
    }

    SUBCASE("skips non-required rules when the attribute is omitted") {
        std::array<ID, 2> const ids{41, 42};
        auto dataset = make_empty_dataset(false, "input");
        dataset.add_buffer(TestComponent::name, ids.size(), ids.size(), nullptr, nullptr);
        dataset.add_attribute_buffer(TestComponent::name, TestInput::id_name, ids.data());
        ValidationContext context{.input = dataset};
        int calls{};
        auto const rule =
            make_input_rule(typed_field<decltype(TestInput::value)>(TestInput::value_name), CountingRule{calls, true});
        Issues issues;

        rule.apply(TestComponent::name, context, issues, na_Idx);

        CHECK(issues.empty());
        CHECK(calls == 0);
    }

    SUBCASE("direct rules and factories support mixed row and columnar components") {
        std::array<TestInput, 2> const row_data{{{.id = 51, .value = -1.0}, {.id = 52, .value = 1.0}}};
        std::array<ID, 2> const columnar_ids{61, 62};
        std::array<double, 2> const columnar_values{-2.0, 2.0};
        auto dataset = make_empty_dataset(false, "input");
        dataset.add_buffer(TestComponent::name, row_data.size(), row_data.size(), nullptr, row_data.data());
        dataset.add_buffer(TestComponent2::name, columnar_ids.size(), columnar_ids.size(), nullptr, nullptr);
        dataset.add_attribute_buffer(TestComponent2::name, TestInput::id_name, columnar_ids.data());
        dataset.add_attribute_buffer(TestComponent2::name, TestInput::value_name, columnar_values.data());
        ValidationContext const context{.input = dataset, .options = {.calculation_type = CalculationType::power_flow}};

        auto const check_rule = [&context](auto const& rule) {
            Issues issues;
            rule.apply(TestComponent::name, context, issues, na_Idx);
            rule.apply(TestComponent2::name, context, issues, na_Idx);

            REQUIRE(issues.size() == 2);
            CHECK(issues[0].component == TestComponent::name);
            CHECK(issues[0].fields == std::vector<std::string>{TestInput::value_name});
            CHECK(issues[0].ids == std::vector<ID>{51});
            CHECK(issues[1].component == TestComponent2::name);
            CHECK(issues[1].fields == std::vector<std::string>{TestInput::value_name});
            CHECK(issues[1].ids == std::vector<ID>{61});
        };

        SUBCASE("direct rule") {
            auto const rule =
                make_input_rule(typed_field<decltype(TestInput::value)>(TestInput::value_name), mock_is_negative);
            check_rule(rule);
        }

        SUBCASE("context-dependent factory") {
            int factory_calls{};
            auto const factory = [&factory_calls](ValidationContext const& factory_context) {
                ++factory_calls;
                CHECK(factory_context.options.calculation_type == CalculationType::power_flow);
                return mock_is_negative;
            };
            auto const rule = make_input_rule(typed_field<decltype(TestInput::value)>(TestInput::value_name), factory);
            check_rule(rule);
            CHECK(factory_calls == 2);
        }
    }
}

TEST_CASE("Valid id rule adapter behavior") {
    std::array const rows{TestInput{.id = 41, .value = 0.0}, TestInput{.id = 42, .value = 0.0},
                          TestInput{.id = 43, .value = 0.0}, TestInput{.id = 44, .value = 0.0}};
    auto dataset = make_empty_dataset(false, "input");
    dataset.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
    ValidationContext context{.input = dataset};
    context.id_to_component_element_map = {{41, {.component_type = TestComponent::name, .element_idx = 0}},
                                           {42, {.component_type = TestComponent::name, .element_idx = 1}},
                                           {43, {.component_type = TestComponent2::name, .element_idx = 0}}};

    static constexpr std::array ref_components{std::string_view{TestComponent2::name}};
    auto const rule = make_valid_id_rule(typed_field<decltype(TestInput::id)>(TestInput::id_name), ref_components);
    CHECK(rule.code == RuleCode::invalid_id);

    Issues issues;
    rule.apply(TestComponent::name, context, issues, na_Idx);

    REQUIRE(issues.size() == 1);
    CHECK(issues.front().rule == RuleCode::invalid_id);
    CHECK(issues.front().component == TestComponent::name);
    CHECK(issues.front().fields == std::vector<std::string>{TestInput::id_name});
    CHECK(issues.front().ids == std::vector<ID>{41, 42, 44});
}

TEST_CASE("Filtered valid id rule adapter behavior") {
    std::array const rows{TestInput{.id = 41, .value = 1.0}, TestInput{.id = 42, .value = 1.0},
                          TestInput{.id = 43, .value = 2.0}, TestInput{.id = 44, .value = 2.0},
                          TestInput{.id = 45, .value = power_grid_model::nan}};
    auto dataset = make_empty_dataset(false, "input");
    dataset.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
    ValidationContext context{.input = dataset};
    context.id_to_component_element_map = {{41, {.component_type = TestComponent::name, .element_idx = 0}},
                                           {42, {.component_type = TestComponent2::name, .element_idx = 0}},
                                           {43, {.component_type = TestComponent::name, .element_idx = 2}},
                                           {44, {.component_type = TestComponent2::name, .element_idx = 1}},
                                           {45, {.component_type = TestComponent2::name, .element_idx = 2}}};

    using FilterTableEntry = std::pair<double, std::span<std::string_view const>>;
    static constexpr std::array component_category_1{std::string_view{TestComponent::name}};
    static constexpr std::array component_category_2{std::string_view{TestComponent2::name}};
    static constexpr std::array value_to_ref_components{FilterTableEntry{1.0, component_category_2},
                                                        FilterTableEntry{2.0, component_category_1}};
    auto const rule = make_filtered_valid_id_rule(typed_field<decltype(TestInput::id)>(TestInput::id_name),
                                                  typed_field<decltype(TestInput::value)>(TestInput::value_name),
                                                  value_to_ref_components);
    CHECK(rule.code == RuleCode::invalid_id);

    Issues issues;
    SUBCASE("row data") {
        rule.apply(TestComponent::name, context, issues, na_Idx);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::invalid_id);
        CHECK(issues.front().fields == std::vector<std::string>{TestInput::id_name, TestInput::value_name});
        CHECK(issues.front().ids == std::vector<ID>{41, 44});
    }

    SUBCASE("missing filter column checks nothing") {
        std::array const ids{ID{41}, ID{42}};
        auto columnar_dataset = make_empty_dataset(false, "input");
        columnar_dataset.add_buffer(TestComponent::name, ids.size(), ids.size(), nullptr, nullptr);
        columnar_dataset.add_attribute_buffer(TestComponent::name, TestInput::id_name, ids.data());
        ValidationContext columnar_context{.input = columnar_dataset};
        columnar_context.id_to_component_element_map = context.id_to_component_element_map;

        rule.apply(TestComponent::name, columnar_context, issues, na_Idx);

        CHECK(issues.empty());
    }
}

TEST_CASE("Unary rule adapter behavior for update data") {
    std::array<TestInput, 2> const input_rows{{{.id = 41, .value = power_grid_model::nan}, {.id = 42, .value = 1.0}}};
    std::array<ID, 2> const input_ids{input_rows[0].id, input_rows[1].id};
    std::array<double, 2> const input_values{input_rows[0].value, input_rows[1].value};

    std::array<TestUpdate, 2> const update_rows{
        {{.id = 41, .value = -1.0}, {.id = 42, .value = power_grid_model::nan}}};
    std::array<ID, 2> const update_ids{update_rows[0].id, update_rows[1].id};
    std::array<double, 2> const update_values{update_rows[0].value, update_rows[1].value};

    auto const make_input = [&](bool input_columnar) {
        auto input = make_empty_dataset(false, "input");
        if (input_columnar) {
            input.add_buffer(TestComponent::name, input_ids.size(), input_ids.size(), nullptr, nullptr);
            input.add_attribute_buffer(TestComponent::name, TestInput::id_name, input_ids.data());
            input.add_attribute_buffer(TestComponent::name, TestInput::value_name, input_values.data());
        } else {
            input.add_buffer(TestComponent::name, input_rows.size(), input_rows.size(), nullptr, input_rows.data());
        }
        return input;
    };

    auto const make_context = [](auto const& input, auto const& update, DataValidatorOptions options = {}) {
        ValidationContext context{.input = input, .update = update, .options = options};
        Issues id_issues;
        check_input_ids(context, id_issues);
        CHECK(id_issues.empty());
        return context;
    };

    SUBCASE("maps one field to an issue and skips nan updates") {
        auto const nan_rule =
            make_update_rule(typed_field<decltype(TestUpdate::value)>(TestUpdate::value_name), mock_is_nan);
        auto const negative_rule =
            make_update_rule(typed_field<decltype(TestUpdate::value)>(TestUpdate::value_name), mock_is_negative);

        CHECK(nan_rule.code == RuleCode::missing_value);
        CHECK(negative_rule.code == RuleCode::not_greater_than_zero);

        auto const check_formats = [&](bool input_columnar, bool update_columnar) {
            auto const input = make_input(input_columnar);
            auto update = make_empty_dataset(true, "update");
            if (update_columnar) {
                update.add_buffer(TestComponent::name, update_ids.size(), update_ids.size(), nullptr, nullptr);
                update.add_attribute_buffer(TestComponent::name, TestUpdate::id_name, update_ids.data());
                update.add_attribute_buffer(TestComponent::name, TestUpdate::value_name, update_values.data());
            } else {
                update.add_buffer(TestComponent::name, update_rows.size(), update_rows.size(), nullptr,
                                  update_rows.data());
            }

            auto context = make_context(input, update);

            Issues issues;
            nan_rule.apply(TestComponent::name, context, issues, 0);
            CHECK(issues.empty());

            negative_rule.apply(TestComponent::name, context, issues, 0);
            REQUIRE(issues.size() == 1);
            CHECK(issues.front().rule == RuleCode::not_greater_than_zero);
            CHECK(issues.front().component == TestComponent::name);
            CHECK(issues.front().fields == std::vector<std::string>{TestUpdate::value_name});
            CHECK(issues.front().ids == std::vector<ID>{41});
        };

        SUBCASE("row input and row update") { check_formats(false, false); }
        SUBCASE("row input and columnar update") { check_formats(false, true); }
        SUBCASE("columnar input and row update") { check_formats(true, false); }
        SUBCASE("columnar input and columnar update") { check_formats(true, true); }
    }

    SUBCASE("omitted update column skips rule evaluation") {
        auto const check_missing_update_column = [&](bool input_columnar) {
            auto const input = make_input(input_columnar);
            auto update = make_empty_dataset(true, "update");
            update.add_buffer(TestComponent::name, update_ids.size(), update_ids.size(), nullptr, nullptr);
            update.add_attribute_buffer(TestComponent::name, TestUpdate::id_name, update_ids.data());

            auto context = make_context(input, update);

            Issues issues;
            int calls{};
            auto const rule = make_update_rule(typed_field<decltype(TestUpdate::value)>(TestUpdate::value_name),
                                               CountingRule{calls, true});

            rule.apply(TestComponent::name, context, issues, 0);

            CHECK(issues.empty());
            CHECK(calls == 0);
        };

        SUBCASE("row input") { check_missing_update_column(false); }
        SUBCASE("columnar input") { check_missing_update_column(true); }
    }

    SUBCASE("sparse updates are evaluated independently per scenario") {
        auto const rule =
            make_update_rule(typed_field<decltype(TestUpdate::value)>(TestUpdate::value_name), mock_is_negative);

        std::array<Idx, 3> const indptr{0, 1, 2};
        std::array<TestUpdate, 2> const sparse_rows{{{.id = 41, .value = -1.0}, {.id = 42, .value = 2.0}}};
        std::array<ID, 2> const sparse_ids{sparse_rows[0].id, sparse_rows[1].id};
        std::array<double, 2> const sparse_values{sparse_rows[0].value, sparse_rows[1].value};

        auto const check_formats = [&](bool input_columnar, bool update_columnar) {
            auto const input = make_input(input_columnar);
            auto update = make_empty_dataset(true, "update", 2);
            if (update_columnar) {
                update.add_buffer(TestComponent::name, -1, sparse_ids.size(), indptr.data(), nullptr);
                update.add_attribute_buffer(TestComponent::name, TestUpdate::id_name, sparse_ids.data());
                update.add_attribute_buffer(TestComponent::name, TestUpdate::value_name, sparse_values.data());
            } else {
                update.add_buffer(TestComponent::name, -1, sparse_rows.size(), indptr.data(), sparse_rows.data());
            }
            auto context = make_context(input, update);

            Issues issues;
            rule.apply(TestComponent::name, context, issues, 0);
            REQUIRE(issues.size() == 1);
            CHECK(issues.front().ids == std::vector<ID>{41});

            rule.apply(TestComponent::name, context, issues, 1);
            CHECK(issues.size() == 1);
        };

        SUBCASE("row input and row update") { check_formats(false, false); }
        SUBCASE("row input and columnar update") { check_formats(false, true); }
        SUBCASE("columnar input and row update") { check_formats(true, false); }
        SUBCASE("columnar input and columnar update") { check_formats(true, true); }
    }

    SUBCASE("handles non-provided IDs equivalently to providing all IDs from the input data") {
        auto const apply_rule = [&](bool input_columnar, bool provide_ids) {
            auto const input = make_input(input_columnar);
            auto update = make_empty_dataset(true, "update");
            update.add_buffer(TestComponent::name, update_values.size(), update_values.size(), nullptr, nullptr);
            if (provide_ids) {
                update.add_attribute_buffer(TestComponent::name, TestUpdate::id_name, update_ids.data());
            }
            update.add_attribute_buffer(TestComponent::name, TestUpdate::value_name, update_values.data());

            auto context = make_context(input, update);

            Issues issues;
            auto const rule =
                make_update_rule(typed_field<decltype(TestUpdate::value)>(TestUpdate::value_name), mock_is_negative);

            rule.apply(TestComponent::name, context, issues, 0);

            return issues;
        };

        for (bool const input_columnar : {false, true}) {
            auto const without_ids = apply_rule(input_columnar, false);
            auto const with_ids = apply_rule(input_columnar, true);

            REQUIRE(without_ids.size() == 1);
            REQUIRE(with_ids.size() == 1);
            CHECK(without_ids.front().ids == std::vector<ID>{41});
            CHECK(with_ids.front().ids == std::vector<ID>{41});
        }
    }

    SUBCASE("empty scenarios skip evaluation") {
        auto const input = make_input(false);

        SUBCASE("empty middle scenario") {
            std::array<Idx, 4> const indptr{0, 1, 1, 2};
            std::array<ID, 2> const repeated_ids{41, 41};
            std::array<double, 2> const repeated_values{1.0, 2.0};
            auto update = make_empty_dataset(true, "update", 3);
            update.add_buffer(TestComponent::name, -1, repeated_ids.size(), indptr.data(), nullptr);
            update.add_attribute_buffer(TestComponent::name, TestUpdate::id_name, repeated_ids.data());
            update.add_attribute_buffer(TestComponent::name, TestUpdate::value_name, repeated_values.data());

            auto context = make_context(input, update);

            int calls{};
            auto const rule = make_update_rule(typed_field<decltype(TestUpdate::value)>(TestUpdate::value_name),
                                               CountingRule{calls, true});
            Issues issues;
            CHECK(calls == 0);
            REQUIRE(issues.empty());

            rule.apply(TestComponent::name, context, issues, 0);
            CHECK(calls == 1);
            REQUIRE(issues.size() == 1);
            CHECK(issues[0].ids == std::vector<ID>{41});

            rule.apply(TestComponent::name, context, issues, 1);
            CHECK(calls == 1);
            REQUIRE(issues.size() == 1);
            CHECK(issues[0].ids == std::vector<ID>{41});

            rule.apply(TestComponent::name, context, issues, 2);
            CHECK(calls == 2);
            REQUIRE(issues.size() == 2);
            CHECK(issues[0].ids == std::vector<ID>{41});
            CHECK(issues[1].ids == std::vector<ID>{41});
        }

        SUBCASE("empty first scenario does not re-initialize on later scenarios") {
            std::array<Idx, 3> const indptr{0, 0, 1};
            std::array<ID, 1> const single_id{41};
            std::array<double, 1> const single_value{1.0};
            auto update = make_empty_dataset(true, "update", 2);
            update.add_buffer(TestComponent::name, -1, single_id.size(), indptr.data(), nullptr);
            update.add_attribute_buffer(TestComponent::name, TestUpdate::id_name, single_id.data());
            update.add_attribute_buffer(TestComponent::name, TestUpdate::value_name, single_value.data());

            auto context = make_context(input, update);

            auto const rule =
                make_update_rule(typed_field<decltype(TestUpdate::value)>(TestUpdate::value_name), mock_is_negative);
            Issues issues;

            rule.apply(TestComponent::name, context, issues, 0);
            CHECK(issues.empty());

            rule.apply(TestComponent::name, context, issues, 1);
            CHECK(issues.empty());
        }
    }

    SUBCASE("conditional update rules are only applied for applicable calculation options") {
        auto const input = make_input(false);
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, update_rows.size(), update_rows.size(), nullptr, update_rows.data());

        auto const rule = make_update_rule(typed_field<decltype(TestUpdate::value)>(TestUpdate::value_name),
                                           mock_is_negative, ConditionalValidationType::only_power_flow);

        SUBCASE("not applicable skips rule") {
            DataValidatorOptions const options{.calculation_type = CalculationType::state_estimation};
            ValidationRegistry const registry{
                {.component = TestComponent::name, .input_rules = {}, .batch_rules = {rule}}};

            auto const report = validation::detail::validate_batch_with_registry(input, update, options, registry);
            CHECK(report.valid());
        }

        SUBCASE("applicable evaluates rule") {
            DataValidatorOptions const options{.calculation_type = CalculationType::power_flow};
            ValidationRegistry const registry{
                {.component = TestComponent::name, .input_rules = {}, .batch_rules = {rule}}};

            auto const report = validation::detail::validate_batch_with_registry(input, update, options, registry);
            REQUIRE(report.scopes.size() == 1);
            REQUIRE(report.scopes.front().issues.size() == 1);
            CHECK(report.scopes.front().issues.front().ids == std::vector<ID>{41});
        }
    }

    SUBCASE("multiple rules on the same attribute are evaluated independently") {
        auto const input = make_input(false);
        std::array<TestUpdate, 4> const multi_scenario_rows{{{.id = 41, .value = -1.0},
                                                             {.id = 42, .value = power_grid_model::nan},
                                                             {.id = 41, .value = 1.0},
                                                             {.id = 42, .value = 2.0}}};
        auto update = make_empty_dataset(true, "update", 2);
        update.add_buffer(TestComponent::name, 2, multi_scenario_rows.size(), nullptr, multi_scenario_rows.data());
        auto context = make_context(input, update);

        int calls{};
        auto const negative_rule =
            make_update_rule(typed_field<decltype(TestUpdate::value)>(TestUpdate::value_name), mock_is_negative);
        auto const counting_rule = make_update_rule(typed_field<decltype(TestUpdate::value)>(TestUpdate::value_name),
                                                    CountingRule{calls, true});

        Issues issues_s0;
        negative_rule.apply(TestComponent::name, context, issues_s0, 0);

        counting_rule.apply(TestComponent::name, context, issues_s0, 0);
        CHECK(calls == 1);
        REQUIRE(issues_s0.size() == 2);
        CHECK(issues_s0[0].rule == RuleCode::not_greater_than_zero);
        CHECK(issues_s0[0].ids == std::vector<ID>{41});
        CHECK(issues_s0[1].rule == RuleCode::infinity);
        CHECK(issues_s0[1].ids == std::vector<ID>{41});

        Issues issues_s1;
        negative_rule.apply(TestComponent::name, context, issues_s1, 1);

        counting_rule.apply(TestComponent::name, context, issues_s1, 1);
        CHECK(calls == 3);
        REQUIRE(issues_s1.size() == 1);
        CHECK(issues_s1.front().rule == RuleCode::infinity);
        CHECK(issues_s1.front().ids == std::vector<ID>{41, 42});
    }
}

TEST_CASE("Unary rule metadata dispatch") {
    SUBCASE("absent component is not evaluated") {
        auto const dataset = make_empty_dataset(false, "input");
        ValidationContext context{.input = dataset};
        int calls{};
        Issues issues;
        auto const rule =
            make_input_rule(typed_field<decltype(TestInput::value)>(TestInput::value_name), CountingRule{calls, true});

        rule.apply(TestComponent::name, context, issues, na_Idx);

        CHECK(calls == 0);
        CHECK(issues.empty());
    }

    SUBCASE("rule and field CType must be compatible") {
        std::array<TestInput, 1> const rows{{{.id = 24}}};
        auto dataset = make_empty_dataset(false, "input");
        dataset.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
        ValidationContext context{.input = dataset};
        Issues issues;
        auto const rule = make_input_rule(typed_field<double>(TestInput::id_name), rules::is_finite);

        CHECK_THROWS_AS(rule.apply(TestComponent::name, context, issues, na_Idx), UnreachableHit);
    }
}

TEST_CASE("Multi-field rule adapter behavior") {
    std::array<TestInput, 4> const rows{{{.id = 41, .other = 0.0, .value = 0.0},
                                         {.id = 42, .other = power_grid_model::nan, .value = 1.0},
                                         {.id = 43, .other = power_grid_model::nan, .value = power_grid_model::nan},
                                         {.id = 44, .other = 1.0, .value = 2.0}}};
    auto dataset = make_empty_dataset(false, "input");
    dataset.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
    ValidationContext context{.input = dataset};

    SUBCASE("maps all invalid rows to one multi-field issue") {
        auto const rule = make_input_rule(std::tuple{typed_field<decltype(TestInput::other)>(TestInput::other_name),
                                                     typed_field<decltype(TestInput::value)>(TestInput::value_name)},
                                          rules::not_both_zero);

        CHECK(rule.code == RuleCode::two_values_zero);

        Issues issues;
        rule.apply(TestComponent::name, context, issues, na_Idx);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().fields == std::vector<std::string>{TestInput::other_name, TestInput::value_name});
        CHECK(issues.front().ids == std::vector<ID>{41});
    }

    SUBCASE("missing-group adapters retain field names and ID selection") {
        auto const partial_rule =
            make_input_rule(std::tuple{typed_field<decltype(TestInput::other)>(TestInput::other_name),
                                       typed_field<decltype(TestInput::value)>(TestInput::value_name)},
                            rules::no_strict_subset_missing);
        auto const all_missing_rule =
            make_input_rule(std::tuple{typed_field<decltype(TestInput::other)>(TestInput::other_name),
                                       typed_field<decltype(TestInput::value)>(TestInput::value_name)},
                            rules::not_all_missing);

        Issues partial_issues;
        partial_rule.apply(TestComponent::name, context, partial_issues, na_Idx);
        REQUIRE(partial_issues.size() == 1);
        CHECK(partial_issues.front().ids == std::vector<ID>{42});

        Issues all_missing_issues;
        all_missing_rule.apply(TestComponent::name, context, all_missing_issues, na_Idx);
        REQUIRE(all_missing_issues.size() == 1);
        CHECK(all_missing_issues.front().ids == std::vector<ID>{43});
    }

    SUBCASE("supports heterogeneous typed fields") {
        auto heterogeneous_rule =
            make_input_rule(std::tuple{typed_field<ID>(TestInput::id_name), typed_field<double>(TestInput::value_name)},
                            rules::no_strict_subset_missing);
        Issues issues;

        heterogeneous_rule.apply(TestComponent::name, context, issues, na_Idx);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().ids == std::vector<ID>{43});
    }

    SUBCASE("passes heterogeneous fields to the rule in tuple order") {
        auto ordered_rule = make_input_rule(
            std::tuple{typed_field<ID>(TestInput::id_name), typed_field<double>(TestInput::value_name)}, OrderedRule{});
        Issues issues;

        ordered_rule.apply(TestComponent::name, context, issues, na_Idx);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().ids == std::vector<ID>{44});
    }

    SUBCASE("supports columnar input without materializing records") {
        std::array<ID, 2> const ids{71, 72};
        std::array<double, 2> const other{0.0, 1.0};
        std::array<double, 2> const value{0.0, 0.0};
        auto columnar = make_empty_dataset(false, "input");
        columnar.add_buffer(TestComponent::name, ids.size(), ids.size(), nullptr, nullptr);
        columnar.add_attribute_buffer(TestComponent::name, TestInput::id_name, ids.data());
        columnar.add_attribute_buffer(TestComponent::name, TestInput::other_name, other.data());
        columnar.add_attribute_buffer(TestComponent::name, TestInput::value_name, value.data());
        ValidationContext columnar_context{.input = columnar};
        auto const rule = make_input_rule(std::tuple{typed_field<decltype(TestInput::other)>(TestInput::other_name),
                                                     typed_field<decltype(TestInput::value)>(TestInput::value_name)},
                                          rules::not_both_zero);

        Issues issues;
        rule.apply(TestComponent::name, columnar_context, issues, na_Idx);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().ids == std::vector<ID>{71});
    }

    SUBCASE("comparison rules report all participating fields") {
        auto const rule = make_input_rule(std::tuple{typed_field<decltype(TestInput::other)>(TestInput::other_name),
                                                     typed_field<decltype(TestInput::value)>(TestInput::value_name)},
                                          rules::is_greater_or_equal);

        Issues issues;
        rule.apply(TestComponent::name, context, issues, na_Idx);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::not_greater_or_equal);
        CHECK(issues.front().fields == std::vector<std::string>{TestInput::other_name, TestInput::value_name});
        CHECK(issues.front().reference.empty());
        CHECK(issues.front().ids == std::vector<ID>{44});
    }

    SUBCASE("enabled-identical reports all enabled IDs") {
        std::array<TestInput, 3> const rows_with_status{{{.id = 10, .other = 1.0, .value = 2.0},
                                                         {.id = 11, .other = 1.0, .value = 3.0},
                                                         {.id = 12, .other = 0.0, .value = 4.0}}};
        auto status_dataset = make_empty_dataset(false, "input");
        status_dataset.add_buffer(TestComponent::name, rows_with_status.size(), rows_with_status.size(), nullptr,
                                  rows_with_status.data());
        ValidationContext status_context{.input = status_dataset};
        auto const rule = specialized::make_all_enabled_identical_rule(
            typed_field<decltype(TestInput::value)>(TestInput::value_name),
            typed_field<decltype(TestInput::other)>(TestInput::other_name));

        Issues issues;
        rule.apply(TestComponent::name, status_context, issues, na_Idx);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::not_identical);
        CHECK(issues.front().fields == std::vector<std::string>{TestInput::value_name, TestInput::other_name});
        CHECK(issues.front().ids == std::vector<ID>{10, 11});
    }

    SUBCASE("update rules combine partial updates with input values") {
        std::array<TestInput, 2> const input_rows{
            {{.id = 51, .other = 1.0, .value = 1.0}, {.id = 52, .other = 2.0, .value = 2.0}}};
        std::array<TestUpdate, 2> const update_rows{
            {{.id = 51, .other = 0.0, .value = power_grid_model::nan}, {.id = 52, .other = 0.0, .value = 0.0}}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, input_rows.size(), input_rows.size(), nullptr, input_rows.data());
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, update_rows.size(), update_rows.size(), nullptr, update_rows.data());
        ValidationContext update_context{.input = input, .update = update};
        Issues id_issues;
        check_input_ids(update_context, id_issues);
        CHECK(id_issues.empty());
        auto const rule = make_update_rule(std::tuple{typed_field<decltype(TestInput::other)>(TestInput::other_name),
                                                      typed_field<decltype(TestInput::value)>(TestInput::value_name)},
                                           rules::not_both_zero);

        Issues issues;
        rule.apply(TestComponent::name, update_context, issues, 0);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().ids == std::vector<ID>{52});
        CHECK(issues.front().fields == std::vector<std::string>{TestInput::other_name, TestInput::value_name});
    }

    SUBCASE("update rules skip unchanged rows and only resolve updated rows from the input") {
        std::array<TestInput, 2> const input_rows{
            {{.id = 51, .other = 0.0, .value = 0.0}, {.id = 52, .other = 1.0, .value = 1.0}}};
        std::array<TestUpdate, 2> const update_rows{
            {{.id = 51, .other = power_grid_model::nan, .value = power_grid_model::nan},
             {.id = 52, .other = 0.0, .value = power_grid_model::nan}}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, input_rows.size(), input_rows.size(), nullptr, input_rows.data());
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, update_rows.size(), update_rows.size(), nullptr, update_rows.data());
        ValidationContext update_context{.input = input, .update = update};
        Issues id_issues;
        check_input_ids(update_context, id_issues);
        CHECK(id_issues.empty());
        auto const rule = make_update_rule(std::tuple{typed_field<decltype(TestInput::other)>(TestInput::other_name),
                                                      typed_field<decltype(TestInput::value)>(TestInput::value_name)},
                                           rules::not_both_zero);

        Issues issues;
        rule.apply(TestComponent::name, update_context, issues, 0);

        CHECK(issues.empty());
    }

    SUBCASE("update rules treat omitted columnar fields as missing") {
        std::array<TestInput, 1> const input_rows{{{.id = 81, .other = 1.0, .value = 2.0}}};
        std::array<ID, 1> const update_ids{81};
        std::array<double, 1> const update_other{0.0};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, input_rows.size(), input_rows.size(), nullptr, input_rows.data());
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, update_ids.size(), update_ids.size(), nullptr, nullptr);
        update.add_attribute_buffer(TestComponent::name, TestUpdate::id_name, update_ids.data());
        update.add_attribute_buffer(TestComponent::name, TestUpdate::other_name, update_other.data());
        ValidationContext update_context{.input = input, .update = update};
        Issues id_issues;
        check_input_ids(update_context, id_issues);
        CHECK(id_issues.empty());
        auto const rule = make_update_rule(std::tuple{typed_field<decltype(TestInput::other)>(TestInput::other_name),
                                                      typed_field<decltype(TestInput::value)>(TestInput::value_name)},
                                           rules::not_both_zero);

        Issues issues;
        rule.apply(TestComponent::name, update_context, issues, 0);

        CHECK(issues.empty());
    }

    SUBCASE("update rules inherit omitted input columns as missing") {
        std::array<ID, 1> const input_ids{91};
        std::array<ID, 1> const update_ids{91};
        std::array<double, 1> const update_other{1.0};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, input_ids.size(), input_ids.size(), nullptr, nullptr);
        input.add_attribute_buffer(TestComponent::name, TestInput::id_name, input_ids.data());
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, update_ids.size(), update_ids.size(), nullptr, nullptr);
        update.add_attribute_buffer(TestComponent::name, TestUpdate::id_name, update_ids.data());
        update.add_attribute_buffer(TestComponent::name, TestUpdate::other_name, update_other.data());
        ValidationContext update_context{.input = input, .update = update};
        Issues id_issues;
        check_input_ids(update_context, id_issues);
        CHECK(id_issues.empty());
        auto const rule = make_update_rule(std::tuple{typed_field<decltype(TestInput::other)>(TestInput::other_name),
                                                      typed_field<decltype(TestInput::value)>(TestInput::value_name)},
                                           rules::no_strict_subset_missing);

        Issues issues;
        rule.apply(TestComponent::name, update_context, issues, 0);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().ids == std::vector<ID>{91});
    }

    SUBCASE("update rules reject row-count mismatch when IDs are omitted") {
        std::array<TestInput, 2> const input_rows{
            {{.id = 51, .other = 1.0, .value = 1.0}, {.id = 52, .other = 2.0, .value = 2.0}}};
        std::array<double, 1> const update_other{0.0};
        std::array<double, 1> const update_value{0.0};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, input_rows.size(), input_rows.size(), nullptr, input_rows.data());
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, update_other.size(), update_other.size(), nullptr, nullptr);
        update.add_attribute_buffer(TestComponent::name, TestUpdate::other_name, update_other.data());
        update.add_attribute_buffer(TestComponent::name, TestUpdate::value_name, update_value.data());
        ValidationContext update_context{.input = input, .update = update};
        auto const rule = make_update_rule(std::tuple{typed_field<decltype(TestInput::other)>(TestInput::other_name),
                                                      typed_field<decltype(TestInput::value)>(TestInput::value_name)},
                                           rules::not_both_zero);
        Issues issues;

        CHECK_THROWS_AS(rule.apply(TestComponent::name, update_context, issues, 0), DatasetError);
    }

    SUBCASE("update comparison rules use effective input values") {
        std::array<TestInput, 2> const input_rows{
            {{.id = 51, .other = 1.0, .value = 2.0}, {.id = 52, .other = 1.0, .value = 2.0}}};
        std::array<TestUpdate, 2> const update_rows{{{.id = 51, .other = 3.0, .value = power_grid_model::nan},
                                                     {.id = 52, .other = power_grid_model::nan, .value = 3.0}}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, input_rows.size(), input_rows.size(), nullptr, input_rows.data());
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, update_rows.size(), update_rows.size(), nullptr, update_rows.data());
        ValidationContext update_context{.input = input, .update = update};
        Issues id_issues;
        check_input_ids(update_context, id_issues);
        CHECK(id_issues.empty());
        auto const rule = make_update_rule(std::tuple{typed_field<decltype(TestInput::other)>(TestInput::other_name),
                                                      typed_field<decltype(TestInput::value)>(TestInput::value_name)},
                                           rules::is_greater_or_equal);

        Issues issues;
        rule.apply(TestComponent::name, update_context, issues, 0);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().ids == std::vector<ID>{52});
        CHECK(issues.front().fields == std::vector<std::string>{TestInput::other_name, TestInput::value_name});
        CHECK(issues.front().reference.empty());
    }

    SUBCASE("update comparison rules support a missing leading update column") {
        std::array<TestInput, 2> const input_rows{
            {{.id = 51, .other = 1.0, .value = 2.0}, {.id = 52, .other = 2.0, .value = 3.0}}};
        std::array<double, 2> const update_value{1.0, 2.0};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, input_rows.size(), input_rows.size(), nullptr, input_rows.data());
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, update_value.size(), update_value.size(), nullptr, nullptr);
        update.add_attribute_buffer(TestComponent::name, TestUpdate::value_name, update_value.data());
        ValidationContext update_context{.input = input, .update = update};
        auto const rule = make_update_rule(std::tuple{typed_field<decltype(TestInput::other)>(TestInput::other_name),
                                                      typed_field<decltype(TestInput::value)>(TestInput::value_name)},
                                           rules::is_greater_or_equal);

        Issues issues;
        rule.apply(TestComponent::name, update_context, issues, 0);

        CHECK(issues.empty());
    }

    SUBCASE("enabled-identical update rules aggregate effective input rows") {
        std::array<TestInput, 2> const input_rows{
            {{.id = 61, .other = 1.0, .value = 3.0}, {.id = 62, .other = 1.0, .value = 3.0}}};
        std::array<TestUpdate, 1> const update_rows{{{.id = 62, .value = 4.0}}};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, input_rows.size(), input_rows.size(), nullptr, input_rows.data());
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, update_rows.size(), update_rows.size(), nullptr, update_rows.data());
        ValidationContext update_context{.input = input, .update = update};
        Issues id_issues;
        check_input_ids(update_context, id_issues);
        CHECK(id_issues.empty());
        auto const rule = specialized::make_all_enabled_identical_rule(
            typed_field<decltype(TestInput::value)>(TestInput::value_name),
            typed_field<decltype(TestInput::other)>(TestInput::other_name));

        Issues issues;
        rule.apply(TestComponent::name, update_context, issues, 0);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::not_identical);
        CHECK(issues.front().fields == std::vector<std::string>{TestInput::value_name, TestInput::other_name});
        CHECK(issues.front().ids == std::vector<ID>{61, 62});
    }
}

TEST_CASE("Test check_input_ids") {
    auto dataset = make_empty_dataset(false, "input");
    Issues issues;

    auto const check_element = [](IDToComponentElementMap const& id_map, ID id, std::string_view component,
                                  Idx element_idx) {
        REQUIRE(id_map.contains(id));
        CHECK(id_map.at(id).component_type == component);
        CHECK(id_map.at(id).element_idx == element_idx);
    };

    SUBCASE("empty dataset") {
        ValidationContext context{.input = dataset};
        auto const& id_map = context.id_to_component_element_map;

        check_input_ids(context, issues);

        CHECK(id_map.empty());
        CHECK(issues.empty());
    }

    SUBCASE("unique ids") {
        std::array<TestInput, 2> const rows{{{.id = 1}, {.id = 2}}};
        std::array<ID, 2> const columnar_ids{3, 4};
        dataset.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
        dataset.add_buffer(TestComponent2::name, columnar_ids.size(), columnar_ids.size(), nullptr, nullptr);
        dataset.add_attribute_buffer(TestComponent2::name, TestInput::id_name, columnar_ids.data());

        ValidationContext context{.input = dataset};
        auto const& id_map = context.id_to_component_element_map;

        check_input_ids(context, issues);

        CHECK(issues.empty());
        CHECK(id_map.size() == 4);
        check_element(id_map, 1, TestComponent::name, 0);
        check_element(id_map, 2, TestComponent::name, 1);
        check_element(id_map, 3, TestComponent2::name, 0);
        check_element(id_map, 4, TestComponent2::name, 1);
    }

    SUBCASE("duplicated ids within and across components") {
        std::array<TestInput, 4> const comp1{{{.id = 5}, {.id = 1}, {.id = 5}, {.id = 2}}};
        std::array<ID, 2> const comp2_ids{2, 3};
        std::array<TestInput, 1> const comp3{{{.id = 3}}};
        dataset.add_buffer(TestComponent::name, comp1.size(), comp1.size(), nullptr, comp1.data());
        dataset.add_buffer(TestComponent2::name, comp2_ids.size(), comp2_ids.size(), nullptr, nullptr);
        dataset.add_attribute_buffer(TestComponent2::name, TestInput::id_name, comp2_ids.data());
        dataset.add_buffer(TestComponent3::name, comp3.size(), comp3.size(), nullptr, comp3.data());

        ValidationContext context{.input = dataset};
        auto const& id_map = context.id_to_component_element_map;

        check_input_ids(context, issues);

        // the first occurrence of every id is kept
        REQUIRE(id_map.size() == 4);
        check_element(id_map, 5, TestComponent::name, 0);
        check_element(id_map, 1, TestComponent::name, 1);
        check_element(id_map, 2, TestComponent::name, 3);
        check_element(id_map, 3, TestComponent2::name, 1);

        REQUIRE(issues.size() == 3);
        for (auto const& issue : issues) {
            CHECK(issue.rule == RuleCode::not_unique);
            CHECK(issue.fields == std::vector<std::string>{TestInput::id_name});
        }
        CHECK(issues[0].component == TestComponent::name);
        CHECK(issues[0].ids == std::vector<ID>{2, 5});
        CHECK(issues[1].component == TestComponent2::name);
        CHECK(issues[1].ids == std::vector<ID>{2, 3});
        CHECK(issues[2].component == TestComponent3::name);
        CHECK(issues[2].ids == std::vector<ID>{3});
    }
}
