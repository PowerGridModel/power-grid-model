// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include "validation_test_utils.hpp"

#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/enum.hpp>
#include <power_grid_model/validation/context.hpp>
#include <power_grid_model/validation/issues.hpp>
#include <power_grid_model/validation/options.hpp>
#include <power_grid_model/validation/rule_adapters.hpp>
#include <power_grid_model/validation/rules.hpp>

#include <doctest/doctest.h>

#include <array>

#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace {
struct CountingRule {
    static constexpr power_grid_model::validation::RuleCode code{power_grid_model::validation::RuleCode::infinity};

    CountingRule(int& calls_, bool result_) : calls{&calls_}, result{result_} {}

    int* calls;
    bool result;

    bool operator()(double /*unused*/) const {
        ++(*calls);
        return result;
    }
};
} // namespace

TEST_CASE("Unary rule adapter behavior") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using test::make_empty_dataset;
    using test::TestComponent;
    using test::TestInput;

    SUBCASE("maps one field to an issue") {
        auto const rule = make_unary_rule<&TestInput::value>("value", rules::is_required);
        CHECK(rule.code == RuleCode::missing_value);
        REQUIRE(rule.fields.size() == 1);
        CHECK(rule.fields.front() == TestInput::value_name);

        SUBCASE("row data") {
            std::array<TestInput, 2> const rows{{{.id = 41, .value = power_grid_model::nan}, {.id = 42, .value = 1.0}}};
            auto dataset = make_empty_dataset(false, "input");
            dataset.add_buffer(TestComponent::name, rows.size(), rows.size(), nullptr, rows.data());
            ValidationContext const context{.input = dataset};
            Issues issues;

            rule.apply(TestComponent::name, context, issues);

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
            ValidationContext const context{.input = dataset};
            Issues issues;

            rule.apply(TestComponent::name, context, issues);

            REQUIRE(issues.size() == 1);
            CHECK(issues.front().ids == std::vector<ID>{41});
        }

        SUBCASE("missing column defaults to the field's missing value") {
            std::array<ID, 1> const ids{41};
            auto dataset = make_empty_dataset(false, "input");
            dataset.add_buffer(TestComponent::name, ids.size(), ids.size(), nullptr, nullptr);
            dataset.add_attribute_buffer(TestComponent::name, TestInput::id_name, ids.data());
            ValidationContext const context{.input = dataset};
            Issues issues;

            rule.apply(TestComponent::name, context, issues);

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
            auto const rule = make_unary_rule<&TestInput::value>("value", rules::is_required, condition);
            ValidationContext const context{.input = dataset, .options = options};
            Issues issues;

            rule.apply(TestComponent::name, context, issues);

            CHECK(issues.size() == (applied ? 1 : 0));
        }
    }

    SUBCASE("evaluates a missing attribute default once") {
        std::array<ID, 2> const ids{41, 42};
        auto dataset = make_empty_dataset(false, "input");
        dataset.add_buffer(TestComponent::name, ids.size(), ids.size(), nullptr, nullptr);
        dataset.add_attribute_buffer(TestComponent::name, TestInput::id_name, ids.data());
        ValidationContext const context{.input = dataset};

        SUBCASE("default passes") {
            int calls{};
            auto const rule = make_unary_rule<&TestInput::value>(TestInput::value_name, CountingRule{calls, false});
            Issues issues;

            rule.apply(TestComponent::name, context, issues);

            CHECK(issues.empty());
            CHECK(calls == 1);
        }

        SUBCASE("default fails") {
            int calls{};
            auto const rule = make_unary_rule<&TestInput::value>(TestInput::value_name, CountingRule{calls, true});
            Issues issues;

            rule.apply(TestComponent::name, context, issues);

            REQUIRE(issues.size() == 1);
            CHECK(issues.front().ids == std::vector<ID>{41, 42});
            CHECK(calls == 1);
        }
    }
}

TEST_CASE("Valid id rule adapter behavior") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using test::make_empty_dataset;
    using test::TestComponent;
    using test::TestComponent2;
    using test::TestInput;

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

    rule.apply(TestComponent::name, context, issues);

    REQUIRE(issues.size() == 1);
    CHECK(issues.front().rule == RuleCode::invalid_id);
    CHECK(issues.front().component == TestComponent::name);
    CHECK(issues.front().field == TestInput::id_name);
    CHECK(issues.front().ids == std::vector<ID>{41, 42, 44});
}

TEST_CASE("Filtered valid id rule adapter behavior") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using test::make_empty_dataset;
    using test::TestComponent;
    using test::TestComponent2;
    using test::TestInput;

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
        rule.apply(TestComponent::name, context, issues);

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

        rule.apply(TestComponent::name, columnar_context, issues);

        CHECK(issues.empty());
    }
}

TEST_CASE("Unary rule factory forwards each component span to the callable") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using test::make_empty_dataset;
    using test::TestComponent;
    using test::TestInput;

    bool is_callable_invoked{false};
    int called_on_component_counter{};
    auto const collect_failing_ids = [&is_callable_invoked](ValidationContext const& /*context*/, Issues& issues,
                                                            auto const& component_span, std::string_view component_name,
                                                            CountingRule const& rule) {
        is_callable_invoked = true;
        std::vector<ID> failing_ids;
        for (auto const id : validation::detail::get_ids_span<TestInput>(component_span)) {
            if (rule(0.0)) { // dummy counting call
                failing_ids.push_back(id);
            }
        }
        add_issue(issues, CountingRule::code, component_name, TestInput::id_name, failing_ids);
    };
    auto const make_rule = [&called_on_component_counter, &collect_failing_ids](bool result) {
        return validation::detail::unary_rule_factory<TestInput, CountingRule>(
            TestInput::id_name, ValidationDatasetType::input, collect_failing_ids,
            CountingRule{called_on_component_counter, result});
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
        ValidationContext const context{.input = dataset};

        make_rule(is_rule_not_satisfied).apply(TestComponent::name, context, issues);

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
        ValidationContext const context{.input = dataset};

        make_rule(!is_rule_not_satisfied).apply(TestComponent::name, context, issues);

        CHECK(is_callable_invoked);
        CHECK(called_on_component_counter == size);
        CHECK(issues.empty());
    }

    SUBCASE("empty dataset") {
        auto const dataset = make_empty_dataset(false, "input");
        ValidationContext const context{.input = dataset};

        make_rule(true).apply(TestComponent::name, context, issues);

        CHECK(is_callable_invoked);
        CHECK(called_on_component_counter == 0);
        CHECK(issues.empty());
    }
}

TEST_CASE("Test check_input_ids") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using namespace test;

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
