// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include "validation_test_utils.hpp"

#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/enum.hpp>
#include <power_grid_model/common/three_phase_tensor.hpp>
#include <power_grid_model/validation/context.hpp>
#include <power_grid_model/validation/issues.hpp>
#include <power_grid_model/validation/options.hpp>
#include <power_grid_model/validation/rule_adapters.hpp>
#include <power_grid_model/validation/rules.hpp>

#include <doctest/doctest.h>

#include <array>
#include <span>
#include <string_view>
#include <unordered_set>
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
} // namespace

TEST_CASE("Unary rule adapter behavior for input data") {
    SUBCASE("maps one field to an issue") {
        auto const rule = make_unary_rule<&TestInput::value>("value", mock_is_nan);
        CHECK(rule.code == RuleCode::missing_value);
        REQUIRE(rule.fields.size() == 1);
        CHECK(rule.fields.front() == TestInput::value_name);

        SUBCASE("row data") {
            std::array<TestInput, 2> const rows{{{.id = 41, .value = power_grid_model::nan}, {.id = 42, .value = 1.0}}};
            auto dataset = make_empty_dataset(false, "input");
            dataset.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
            ValidationContext context{.input = dataset};
            Issues issues;

            rule.apply(TestComponent::name, context, issues, na_Idx);

            REQUIRE(issues.size() == 1);
            CHECK(issues.front().component == TestComponent::name);
            CHECK(issues.front().field == TestInput::value_name);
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
            auto const rule = make_unary_rule<&TestInput::value>("value", mock_is_nan, condition);
            ValidationContext context{.input = dataset, .options = options};
            Issues issues;

            rule.apply(TestComponent::name, context, issues, na_Idx);

            CHECK(issues.size() == (applied ? 1 : 0));
        }
    }

    SUBCASE("evaluates a missing attribute default once") {
        std::array<ID, 2> const ids{41, 42};
        auto dataset = make_empty_dataset(false, "input");
        dataset.add_buffer(TestComponent::name, ids.size(), ids.size(), nullptr, nullptr);
        dataset.add_attribute_buffer(TestComponent::name, TestInput::id_name, ids.data());
        ValidationContext context{.input = dataset};

        SUBCASE("default passes") {
            int calls{};
            auto const rule = make_unary_rule<&TestInput::value>(TestInput::value_name, CountingRule{calls, false});
            Issues issues;

            rule.apply(TestComponent::name, context, issues, na_Idx);

            CHECK(issues.empty());
            CHECK(calls == 1);
        }

        SUBCASE("default fails") {
            int calls{};
            auto const rule = make_unary_rule<&TestInput::value>(TestInput::value_name, CountingRule{calls, true});
            Issues issues;

            rule.apply(TestComponent::name, context, issues, na_Idx);

            REQUIRE(issues.size() == 1);
            CHECK(issues.front().ids == std::vector<ID>{41, 42});
            CHECK(calls == 1);
        }
    }
}

TEST_CASE(("Valid id rule adapter behavior")) {
    // ids of the first component are valid only if they refer to the second component: 41 and 42 refer to the wrong
    // component and 44 is unknown
    std::array const rows{TestInput{.id = 41, .value = 0.0}, TestInput{.id = 42, .value = 0.0},
                          TestInput{.id = 43, .value = 0.0}, TestInput{.id = 44, .value = 0.0}};
    std::array const ref_ids{ID{43}};
    auto dataset = make_empty_dataset(false, "input");
    dataset.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
    dataset.add_buffer(TestComponent2::name, ref_ids.size(), ref_ids.size(), nullptr, nullptr);
    dataset.add_attribute_buffer(TestComponent2::name, TestInput::id_name, ref_ids.data());
    ValidationContext context{.input = dataset};
    context.id_to_component_element_map = {{41, {.component_type = TestComponent::name, .element_idx = 0}},
                                           {42, {.component_type = TestComponent::name, .element_idx = 1}},
                                           {43, {.component_type = TestComponent2::name, .element_idx = 0}}};
    Issues issues;

    static constexpr std::array ref_components{std::string_view{TestComponent2::name}};
    auto const rule = make_valid_id_rule<&TestInput::id>(TestInput::id_name, ref_components);
    CHECK(rule.code == RuleCode::invalid_id);
    REQUIRE(rule.fields.size() == 1);
    CHECK(rule.fields.front() == TestInput::id_name);

    rule.apply(TestComponent::name, context, issues, na_Idx);

    REQUIRE(issues.size() == 1);
    CHECK(issues.front().rule == RuleCode::invalid_id);
    CHECK(issues.front().component == TestComponent::name);
    CHECK(issues.front().field == TestInput::id_name);
    CHECK(issues.front().ids == std::vector<ID>{41, 42, 44});
}

TEST_CASE("Filtered valid id rule adapter behavior") {
    std::array const rows{TestInput{.id = 41, .value = 1.0}, TestInput{.id = 42, .value = 1.0},
                          TestInput{.id = 43, .value = 2.0}, TestInput{.id = 44, .value = 2.0},
                          TestInput{.id = 45, .value = power_grid_model::nan}};
    std::array const ref_ids{ID{42}};
    auto dataset = make_empty_dataset(false, "input");
    dataset.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
    dataset.add_buffer(TestComponent2::name, ref_ids.size(), ref_ids.size(), nullptr, nullptr);
    dataset.add_attribute_buffer(TestComponent2::name, TestInput::id_name, ref_ids.data());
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
    auto const rule = make_filtered_valid_id_rule<&TestInput::id, &TestInput::value>(
        TestInput::id_name, TestInput::value_name, value_to_ref_components);

    CHECK(rule.code == RuleCode::invalid_id);
    REQUIRE(rule.fields.size() == 2);
    CHECK(rule.fields.front() == TestInput::id_name);
    CHECK(rule.fields.back() == TestInput::value_name);

    Issues issues;
    SUBCASE("row data") {
        rule.apply(TestComponent::name, context, issues, na_Idx);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::invalid_id);
        CHECK(issues.front().field == TestInput::id_name);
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

    auto const get_tracker = [](ValidationContext const& context) -> validation::detail::UpdateTracker const& {
        return context.always_updated_indices.at(TestComponent::name).at(TestUpdate::value_name);
    };

    SUBCASE("maps one field to an issue and skips nan updates") {
        auto const nan_rule = make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, mock_is_nan);
        auto const negative_rule = make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, mock_is_negative);

        CHECK(nan_rule.code == RuleCode::missing_value);
        REQUIRE(nan_rule.fields.size() == 1);
        CHECK(nan_rule.fields.front() == TestUpdate::value_name);
        CHECK(negative_rule.code == RuleCode::not_greater_than_zero);
        REQUIRE(negative_rule.fields.size() == 1);
        CHECK(negative_rule.fields.front() == TestUpdate::value_name);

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
            // nan_rule never flags nans in update, only records non-nan updated indices
            // nan checks are deferred to the final input sweep
            nan_rule.apply(TestComponent::name, context, issues, 0);
            CHECK(issues.empty());
            CHECK(get_tracker(context).indices == std::unordered_set<Idx>{0});
            CHECK(get_tracker(context).last_scenario == 0);

            // negative_rule flags invalid non-nan (-1.0 for id 41) and skips nan (id 42)
            negative_rule.apply(TestComponent::name, context, issues, 0);
            REQUIRE(issues.size() == 1);
            CHECK(issues.front().rule == RuleCode::not_greater_than_zero);
            CHECK(issues.front().component == TestComponent::name);
            CHECK(issues.front().field == TestUpdate::value_name);
            CHECK(issues.front().ids == std::vector<ID>{41});
            CHECK(get_tracker(context).indices == std::unordered_set<Idx>{0});
        };

        SUBCASE("row input and row update") { check_formats(false, false); }
        SUBCASE("row input and columnar update") { check_formats(false, true); }
        SUBCASE("columnar input and row update") { check_formats(true, false); }
        SUBCASE("columnar input and columnar update") { check_formats(true, true); }
    }

    SUBCASE("omitted update column skips rule evaluation and depletes update tracker") {
        auto const check_missing_update_column = [&](bool input_columnar) {
            auto const input = make_input(input_columnar);
            auto update = make_empty_dataset(true, "update");
            update.add_buffer(TestComponent::name, update_ids.size(), update_ids.size(), nullptr, nullptr);
            update.add_attribute_buffer(TestComponent::name, TestUpdate::id_name, update_ids.data());

            auto context = make_context(input, update);

            Issues issues;
            int calls{};
            auto const rule =
                make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, CountingRule{calls, true});

            rule.apply(TestComponent::name, context, issues, 0);

            CHECK(issues.empty());
            CHECK(calls == 0);
            CHECK(get_tracker(context).is_depleted());
        };

        SUBCASE("row input") { check_missing_update_column(false); }
        SUBCASE("columnar input") { check_missing_update_column(true); }
    }

    SUBCASE("sparse updates intersect updated indices across scenarios") {
        auto const rule = make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, mock_is_negative);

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
            CHECK(get_tracker(context).indices == std::unordered_set<Idx>{0});
            CHECK_FALSE(get_tracker(context).is_depleted());

            rule.apply(TestComponent::name, context, issues, 1);
            CHECK(issues.size() == 1);
            // the intersection of the indices across across scenario 0 ({0}) and scenario 1 ({1}) is empty ({})
            // everything must be checked in the input then
            CHECK(get_tracker(context).is_depleted());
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
            auto const rule = make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, mock_is_negative);

            rule.apply(TestComponent::name, context, issues, 0);

            return std::pair{issues, get_tracker(context).indices};
        };

        for (bool const input_columnar : {false, true}) {
            auto const [without_ids, without_ids_tracked] = apply_rule(input_columnar, false);
            auto const [with_ids, with_ids_tracked] = apply_rule(input_columnar, true);

            REQUIRE(without_ids.size() == 1);
            REQUIRE(with_ids.size() == 1);
            CHECK(without_ids.front().ids == std::vector<ID>{41});
            CHECK(with_ids.front().ids == std::vector<ID>{41});
            CHECK(without_ids_tracked == std::unordered_set<Idx>{0});
            CHECK(with_ids_tracked == std::unordered_set<Idx>{0});
        }
    }

    SUBCASE("empty scenarios skip evaluation and permanently deplete update tracker") {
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
            auto const rule =
                make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, CountingRule{calls, true});
            Issues issues;
            CHECK(calls == 0);
            REQUIRE(issues.empty());

            rule.apply(TestComponent::name, context, issues, 0);
            CHECK(get_tracker(context).indices == std::unordered_set<Idx>{0});
            CHECK(calls == 1);
            REQUIRE(issues.size() == 1);
            CHECK(issues[0].ids == std::vector<ID>{41});

            rule.apply(TestComponent::name, context, issues, 1);
            CHECK(get_tracker(context).is_depleted());
            CHECK(calls == 1);
            REQUIRE(issues.size() == 1);
            CHECK(issues[0].ids == std::vector<ID>{41});

            rule.apply(TestComponent::name, context, issues, 2);
            CHECK(get_tracker(context).is_depleted());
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

            auto const rule = make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, mock_is_negative);
            Issues issues;

            rule.apply(TestComponent::name, context, issues, 0);
            CHECK(issues.empty());
            CHECK(get_tracker(context).is_depleted());

            rule.apply(TestComponent::name, context, issues, 1);
            CHECK(issues.empty());
            CHECK(get_tracker(context).is_depleted());
        }
    }

    SUBCASE("conditional update rules are only applied for applicable calculation options") {
        auto const input = make_input(false);
        auto update = make_empty_dataset(true, "update");
        update.add_buffer(TestComponent::name, update_rows.size(), update_rows.size(), nullptr, update_rows.data());

        auto const rule = make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, mock_is_negative,
                                                                     ConditionalValidationType::only_power_flow);

        SUBCASE("not applicable skips rule and does not touch tracker") {
            DataValidatorOptions const options{.calculation_type = CalculationType::state_estimation};
            auto context = make_context(input, update, options);

            Issues issues;
            rule.apply(TestComponent::name, context, issues, 0);

            CHECK(issues.empty());
            CHECK(context.always_updated_indices.empty());
        }

        SUBCASE("applicable evaluates rule and updates tracker") {
            DataValidatorOptions const options{.calculation_type = CalculationType::power_flow};
            auto context = make_context(input, update, options);

            Issues issues;
            rule.apply(TestComponent::name, context, issues, 0);

            REQUIRE(issues.size() == 1);
            CHECK(issues.front().ids == std::vector<ID>{41});
            CHECK(get_tracker(context).indices == std::unordered_set<Idx>{0});
        }
    }

    SUBCASE("multiple rules on the same attribute only update tracker once per scenario") {
        auto const input = make_input(false);
        std::array<TestUpdate, 4> const multi_scenario_rows{{{.id = 41, .value = -1.0},
                                                             {.id = 42, .value = power_grid_model::nan},
                                                             {.id = 41, .value = 1.0},
                                                             {.id = 42, .value = 2.0}}};
        auto update = make_empty_dataset(true, "update", 2);
        update.add_buffer(TestComponent::name, 2, multi_scenario_rows.size(), nullptr, multi_scenario_rows.data());
        auto context = make_context(input, update);

        int calls{};
        auto const negative_rule = make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, mock_is_negative);
        auto const counting_rule =
            make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, CountingRule{calls, true});

        Issues issues_s0;
        negative_rule.apply(TestComponent::name, context, issues_s0, 0);
        CHECK(get_tracker(context).last_scenario == 0);
        CHECK(get_tracker(context).indices == std::unordered_set<Idx>{0});

        counting_rule.apply(TestComponent::name, context, issues_s0, 0);
        CHECK(get_tracker(context).last_scenario == 0);
        CHECK(get_tracker(context).indices == std::unordered_set<Idx>{0});
        CHECK(calls == 1);
        REQUIRE(issues_s0.size() == 2);
        CHECK(issues_s0[0].rule == RuleCode::not_greater_than_zero);
        CHECK(issues_s0[0].ids == std::vector<ID>{41});
        CHECK(issues_s0[1].rule == RuleCode::infinity);
        CHECK(issues_s0[1].ids == std::vector<ID>{41});

        Issues issues_s1;
        negative_rule.apply(TestComponent::name, context, issues_s1, 1);
        CHECK(get_tracker(context).last_scenario == 1);
        CHECK(get_tracker(context).indices == std::unordered_set<Idx>{0});

        counting_rule.apply(TestComponent::name, context, issues_s1, 1);
        CHECK(get_tracker(context).last_scenario == 1);
        CHECK(get_tracker(context).indices == std::unordered_set<Idx>{0});
        CHECK(calls == 3);
        REQUIRE(issues_s1.size() == 1);
        CHECK(issues_s1.front().rule == RuleCode::infinity);
        CHECK(issues_s1.front().ids == std::vector<ID>{41, 42});
    }

    SUBCASE("Unary update rule adapter with asymmetric attributes") {
        struct Case {
            RealValue<asymmetric_t> update_value;
            bool fully_updated;
            int expected_calls;
        };
        // phases `b` and `c` of a partial update are nan and keep their (possibly invalid) input value,
        // so such an element must not be tracked as updated
        std::array const cases{
            Case{.update_value = {1.0, 2.0, 3.0}, .fully_updated = true, .expected_calls = 1},
            Case{.update_value = {power_grid_model::nan, power_grid_model::nan, power_grid_model::nan},
                 .fully_updated = false,
                 .expected_calls = 0},
            Case{.update_value = {1.0, power_grid_model::nan, power_grid_model::nan},
                 .fully_updated = false,
                 .expected_calls = 1},
            Case{.update_value = {power_grid_model::nan, 1.0, power_grid_model::nan},
                 .fully_updated = false,
                 .expected_calls = 1},
            Case{.update_value = {power_grid_model::nan, power_grid_model::nan, 1.0},
                 .fully_updated = false,
                 .expected_calls = 1},
            Case{.update_value = {1.0, 1.0, power_grid_model::nan}, .fully_updated = false, .expected_calls = 1},
            Case{.update_value = {1.0, power_grid_model::nan, 1.0}, .fully_updated = false, .expected_calls = 1},
            Case{.update_value = {power_grid_model::nan, 1.0, 1.0}, .fully_updated = false, .expected_calls = 1},
            Case{.update_value = {1.0, 2.0, power_grid_model::nan}, .fully_updated = false, .expected_calls = 1},
        };

        for (auto const& [update_value, fully_updated, expected_calls] : cases) {
            CAPTURE(update_value.transpose());
            std::array<TestInput, 1> const asymmetric_input_rows{
                {{.id = 1, .asym_value = RealValue<asymmetric_t>{-1.0, -1.0, -1.0}}}};
            std::array<TestUpdate, 1> const asymmetric_update_rows{{{.id = 1, .asym_value = update_value}}};

            auto input = make_empty_dataset(false, "input");
            input.add_buffer(TestComponent::name, asymmetric_input_rows.size(), asymmetric_input_rows.size(), nullptr,
                             asymmetric_input_rows.data());
            auto update = make_empty_dataset(true, "update");
            update.add_buffer(TestComponent::name, asymmetric_update_rows.size(), asymmetric_update_rows.size(),
                              nullptr, asymmetric_update_rows.data());

            ValidationContext context{.input = input, .update = update};
            Issues id_issues;
            check_input_ids(context, id_issues);
            REQUIRE(id_issues.empty());

            int calls{};
            auto const rule = make_update_unary_rule<&TestUpdate::asym_value>(TestUpdate::asym_value_name,
                                                                              CountingRule{calls, false});
            Issues issues;
            rule.apply(TestComponent::name, context, issues, 0);

            auto const& tracker =
                context.always_updated_indices.at(TestComponent::name).at(TestUpdate::asym_value_name);
            CHECK(calls == expected_calls);
            CHECK(tracker.indices == (fully_updated ? std::unordered_set<Idx>{0} : std::unordered_set<Idx>{}));
        }
    }
}

TEST_CASE("Unary rule factory behavior") {
    bool is_callable_invoked{false};
    int called_on_component_counter{};
    auto const make_rule = [&is_callable_invoked, &called_on_component_counter](bool result) {
        auto const collect_failing_ids =
            [&is_callable_invoked, rule = CountingRule{called_on_component_counter, result}](
                ValidationContext const& /*context*/, Issues& issues, auto const& component_span,
                std::string_view component_name, Idx /*scenario_idx*/) {
                is_callable_invoked = true;
                std::vector<ID> failing_ids;
                for (auto const id : validation::detail::get_ids_span<TestInput>(component_span)) {
                    if (rule(0.0)) { // dummy counting call
                        failing_ids.push_back(id);
                    }
                }
                add_issue(issues, CountingRule::code, component_name, TestInput::id_name, failing_ids);
            };
        return validation::detail::unary_rule_factory<TestInput, CountingRule>(
            TestInput::id_name, ValidationDatasetType::input, collect_failing_ids);
    };
    Issues issues;
    bool const is_rule_not_satisfied = true;

    SUBCASE("rule definition") {
        auto const rule = make_rule(true);

        CHECK(rule.code == RuleCode::infinity);
        REQUIRE(rule.fields.size() == 1);
        CHECK(rule.fields.front() == TestInput::id_name);
        CHECK(!is_callable_invoked);
        CHECK(called_on_component_counter == 0);
    }

    SUBCASE("row data") {
        std::array<TestInput, 2> const rows{{{.id = 24, .value = 1.0}, {.id = 42, .value = 2.0}}};
        auto const size = rows.size();
        auto dataset = make_empty_dataset(false, "input");
        dataset.add_buffer(TestComponent::name, size, size, nullptr, rows.data());
        ValidationContext context{.input = dataset};

        make_rule(is_rule_not_satisfied).apply(TestComponent::name, context, issues, na_Idx);

        CHECK(is_callable_invoked);
        CHECK(called_on_component_counter == size);
        REQUIRE(issues.size() == 1);
        CHECK(issues.front().component == TestComponent::name);
        CHECK(issues.front().field == TestInput::id_name);
        CHECK(issues.front().ids == std::vector<ID>{24, 42});
    }

    SUBCASE("columnar data") {
        std::array<ID, 2> const ids{53, 23};
        auto dataset = make_empty_dataset(false, "input");
        auto const size = ids.size();
        dataset.add_buffer(TestComponent::name, size, size, nullptr, nullptr);
        dataset.add_attribute_buffer(TestComponent::name, TestInput::id_name, ids.data());
        ValidationContext context{.input = dataset};

        make_rule(!is_rule_not_satisfied).apply(TestComponent::name, context, issues, na_Idx);

        CHECK(is_callable_invoked);
        CHECK(called_on_component_counter == size);
        CHECK(issues.empty());
    }

    SUBCASE("empty dataset") {
        auto const dataset = make_empty_dataset(false, "input");
        ValidationContext context{.input = dataset};

        make_rule(true).apply(TestComponent::name, context, issues, na_Idx);

        CHECK(is_callable_invoked);
        CHECK(called_on_component_counter == 0);
        CHECK(issues.empty());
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
            CHECK(issue.field == TestInput::id_name);
        }
        CHECK(issues[0].component == TestComponent::name);
        CHECK(issues[0].ids == std::vector<ID>{2, 5});
        CHECK(issues[1].component == TestComponent2::name);
        CHECK(issues[1].ids == std::vector<ID>{2, 3});
        CHECK(issues[2].component == TestComponent3::name);
        CHECK(issues[2].ids == std::vector<ID>{3});
    }
}
