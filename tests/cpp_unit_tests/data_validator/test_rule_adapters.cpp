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
#include <string_view>
#include <vector>

namespace {
class CountingRule {
  public:
    static constexpr power_grid_model::validation::RuleCode code{power_grid_model::validation::RuleCode::infinity};

    CountingRule(int& calls, bool result) : calls_{&calls}, result_{result} {}

    bool operator()(double /*unused*/) const {
        ++(*calls_);
        return result_;
    }

  private:
    int* calls_;
    bool result_;
};

class RecordingRule {
  public:
    static constexpr power_grid_model::validation::RuleCode code{power_grid_model::validation::RuleCode::infinity};

    RecordingRule(std::vector<double>& values, bool result) : values_{&values}, result_{result} {}

    bool operator()(double value) const {
        values_->push_back(value);
        return result_;
    }

  private:
    std::vector<double>* values_;
    bool result_;
};

using namespace power_grid_model;
using namespace power_grid_model::validation;
using namespace test;
using test::make_empty_dataset;
using test::TestComponent;
using test::TestInput;
} // namespace

TEST_CASE("Unary rule adapter behavior for input data") {
    SUBCASE("maps one field to an issue") {
        auto const rule = make_unary_rule<&TestInput::value>("value", rules::is_required);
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
            auto const rule = make_unary_rule<&TestInput::value>("value", rules::is_required, condition);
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

TEST_CASE("Unary rule adapter behavior for update data") {
    std::array<TestInput, 2> const input_rows{{{.id = 41, .value = power_grid_model::nan}, {.id = 42, .value = 1.0}}};
    std::array<ID, 2> const input_ids{41, 42};
    std::array<double, 2> const input_values{power_grid_model::nan, 1.0};
    std::array<TestUpdate, 2> const update_rows{{{.id = 41, .value = 1.0}, {.id = 42, .value = power_grid_model::nan}}};
    std::array<ID, 2> const update_ids{41, 42};
    std::array<double, 2> const update_values{1.0, power_grid_model::nan};

    SUBCASE("maps one field to an issue") {
        auto const rule = make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, rules::is_required);

        CHECK(rule.code == RuleCode::missing_value);
        REQUIRE(rule.fields.size() == 1);
        CHECK(rule.fields.front() == TestInput::value_name);

        auto const check_formats = [&](bool input_columnar, bool update_columnar) {
            std::array<TestInput, 2> const mapping_input_rows{
                {{.id = 41, .value = power_grid_model::nan}, {.id = 42, .value = power_grid_model::nan}}};
            std::array<double, 2> const mapping_input_values{power_grid_model::nan, power_grid_model::nan};
            auto input = make_empty_dataset(false, "input");
            if (input_columnar) {
                input.add_buffer(TestComponent::name, input_ids.size(), input_ids.size(), nullptr, nullptr);
                input.add_attribute_buffer(TestComponent::name, TestInput::id_name, input_ids.data());
                input.add_attribute_buffer(TestComponent::name, TestInput::value_name, mapping_input_values.data());
            } else {
                input.add_buffer(TestComponent::name, mapping_input_rows.size(), mapping_input_rows.size(), nullptr,
                                 mapping_input_rows.data());
            }
            auto update = make_empty_dataset(true, "update");
            if (update_columnar) {
                update.add_buffer(TestComponent::name, update_ids.size(), update_ids.size(), nullptr, nullptr);
                update.add_attribute_buffer(TestComponent::name, TestUpdate::id_name, update_ids.data());
                update.add_attribute_buffer(TestComponent::name, TestUpdate::value_name, update_values.data());
            } else {
                update.add_buffer(TestComponent::name, update_rows.size(), update_rows.size(), nullptr,
                                  update_rows.data());
            }
            ValidationContext context{.input = input, .update = update};
            Issues id_issues;
            check_input_ids(context, id_issues);
            CHECK(id_issues.empty());
            Issues issues;

            rule.apply(TestComponent::name, context, issues, 0);

            REQUIRE(issues.size() == 1);
            CHECK(issues.front().component == TestComponent::name);
            CHECK(issues.front().field == TestInput::value_name);
            CHECK(issues.front().ids == std::vector<ID>{42});
        };

        SUBCASE("row input and row update") { check_formats(false, false); }
        SUBCASE("row input and columnar update") { check_formats(false, true); }
        SUBCASE("columnar input and row update") { check_formats(true, false); }
        SUBCASE("columnar input and columnar update") { check_formats(true, true); }

        auto const check_missing_update_column = [&](bool input_columnar) {
            auto input = make_empty_dataset(false, "input");
            if (input_columnar) {
                input.add_buffer(TestComponent::name, input_ids.size(), input_ids.size(), nullptr, nullptr);
                input.add_attribute_buffer(TestComponent::name, TestInput::id_name, input_ids.data());
                input.add_attribute_buffer(TestComponent::name, TestInput::value_name, input_values.data());
            } else {
                input.add_buffer(TestComponent::name, input_rows.size(), input_rows.size(), nullptr, input_rows.data());
            }
            auto update = make_empty_dataset(true, "update");
            update.add_buffer(TestComponent::name, update_ids.size(), update_ids.size(), nullptr, nullptr);
            update.add_attribute_buffer(TestComponent::name, TestUpdate::id_name, update_ids.data());
            ValidationContext context{.input = input, .update = update};
            Issues id_issues;
            check_input_ids(context, id_issues);
            CHECK(id_issues.empty());
            Issues issues;

            rule.apply(TestComponent::name, context, issues, 0);

            REQUIRE(issues.size() == 1);
            CHECK(issues.front().component == TestComponent::name);
            CHECK(issues.front().field == TestInput::value_name);
            CHECK(issues.front().ids == std::vector<ID>{41});
        };

        SUBCASE("missing update column falls back to row input") { check_missing_update_column(false); }
        SUBCASE("missing update column falls back to columnar input") { check_missing_update_column(true); }
    }

    SUBCASE("missing updates fall back to input values per scenario") {
        auto const rule = make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, rules::is_required);
        std::array<Idx, 3> const indptr{0, 1, 2};
        std::array<TestUpdate, 2> const sparse_update_rows{{{.id = 41, .value = 1.0}, {.id = 42, .value = 2.0}}};
        std::array<ID, 2> const sparse_update_ids{41, 42};
        std::array<double, 2> const sparse_update_values{1.0, 2.0};

        auto const check_formats = [&](bool input_columnar, bool update_columnar) {
            auto input = make_empty_dataset(false, "input");
            if (input_columnar) {
                input.add_buffer(TestComponent::name, input_ids.size(), input_ids.size(), nullptr, nullptr);
                input.add_attribute_buffer(TestComponent::name, TestInput::id_name, input_ids.data());
                input.add_attribute_buffer(TestComponent::name, TestInput::value_name, input_values.data());
            } else {
                input.add_buffer(TestComponent::name, input_rows.size(), input_rows.size(), nullptr, input_rows.data());
            }
            auto update = make_empty_dataset(true, "update", 2);
            if (update_columnar) {
                update.add_buffer(TestComponent::name, -1, sparse_update_ids.size(), indptr.data(), nullptr);
                update.add_attribute_buffer(TestComponent::name, TestUpdate::id_name, sparse_update_ids.data());
                update.add_attribute_buffer(TestComponent::name, TestUpdate::value_name, sparse_update_values.data());
            } else {
                update.add_buffer(TestComponent::name, -1, sparse_update_rows.size(), indptr.data(),
                                  sparse_update_rows.data());
            }
            ValidationContext context{.input = input, .update = update};
            Issues id_issues;
            check_input_ids(context, id_issues);
            CHECK(id_issues.empty());
            Issues issues;

            rule.apply(TestComponent::name, context, issues, 0);
            CHECK(issues.empty());
            rule.apply(TestComponent::name, context, issues, 1);

            REQUIRE(issues.size() == 1);
            CHECK(issues.front().ids == std::vector<ID>{41});
        };

        SUBCASE("row input and row update") { check_formats(false, false); }
        SUBCASE("row input and columnar update") { check_formats(false, true); }
        SUBCASE("columnar input and row update") { check_formats(true, false); }
        SUBCASE("columnar input and columnar update") { check_formats(true, true); }
    }

    SUBCASE("evaluates a missing attribute default once if there is a scenario in which it is missing") {
        std::array<Idx, 3> const indptr{0, 1, 2};
        std::array<ID, 2> const update_ids{41, 42};
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, input_ids.size(), input_ids.size(), nullptr, nullptr);
        input.add_attribute_buffer(TestComponent::name, TestInput::id_name, input_ids.data());
        auto update = make_empty_dataset(true, "update", 2);
        update.add_buffer(TestComponent::name, -1, update_ids.size(), indptr.data(), nullptr);
        update.add_attribute_buffer(TestComponent::name, TestUpdate::id_name, update_ids.data());
        ValidationContext context{.input = input, .update = update};
        Issues id_issues;
        check_input_ids(context, id_issues);
        CHECK(id_issues.empty());
        std::vector<double> evaluated_values;
        auto const rule =
            make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, RecordingRule{evaluated_values, true});
        Issues issues;

        rule.apply(TestComponent::name, context, issues, 0);
        rule.apply(TestComponent::name, context, issues, 1);

        REQUIRE(issues.size() == 2);
        CHECK(issues[0].ids == std::vector<ID>{41, 42});
        CHECK(issues[1].ids == std::vector<ID>{41, 42});
        REQUIRE(evaluated_values.size() == 1);
        CHECK(is_nan(evaluated_values.front()));
    }

    SUBCASE("handles non-provided IDs equivalently to providing all IDs from the input data") {
        auto const apply_rule = [&](bool input_columnar, bool provide_ids) {
            auto input = make_empty_dataset(false, "input");
            if (input_columnar) {
                input.add_buffer(TestComponent::name, input_ids.size(), input_ids.size(), nullptr, nullptr);
                input.add_attribute_buffer(TestComponent::name, TestInput::id_name, input_ids.data());
                input.add_attribute_buffer(TestComponent::name, TestInput::value_name, input_values.data());
            } else {
                input.add_buffer(TestComponent::name, input_rows.size(), input_rows.size(), nullptr, input_rows.data());
            }
            auto update = make_empty_dataset(true, "update");
            update.add_buffer(TestComponent::name, update_values.size(), update_values.size(), nullptr, nullptr);
            if (provide_ids) {
                update.add_attribute_buffer(TestComponent::name, TestUpdate::id_name, update_ids.data());
            }
            update.add_attribute_buffer(TestComponent::name, TestUpdate::value_name, update_values.data());
            ValidationContext context{.input = input, .update = update};
            Issues id_issues;
            check_input_ids(context, id_issues);
            CHECK(id_issues.empty());
            Issues issues;
            auto const rule = make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, rules::is_required);

            rule.apply(TestComponent::name, context, issues, 0);

            return issues;
        };

        for (bool const input_columnar : {false, true}) {
            auto without_ids = apply_rule(input_columnar, false);
            auto with_ids = apply_rule(input_columnar, true);

            CHECK(without_ids.empty());
            CHECK(with_ids.empty());
        }
    }

    SUBCASE("non-updated component IDs are checked once for their input") {
        auto input = make_empty_dataset(false, "input");
        input.add_buffer(TestComponent::name, input_rows.size(), input_rows.size(), nullptr, input_rows.data());
        std::array<Idx, 4> const indptr{0, 1, 1, 2};
        std::array<ID, 2> const repeated_update_ids{41, 41};
        std::array<double, 2> const repeated_update_values{1.0, 2.0};
        auto update = make_empty_dataset(true, "update", 3);
        update.add_buffer(TestComponent::name, -1, repeated_update_ids.size(), indptr.data(), nullptr);
        update.add_attribute_buffer(TestComponent::name, TestUpdate::id_name, repeated_update_ids.data());
        update.add_attribute_buffer(TestComponent::name, TestUpdate::value_name, repeated_update_values.data());
        ValidationContext context{.input = input, .update = update};
        Issues id_issues;
        check_input_ids(context, id_issues);
        CHECK(id_issues.empty());
        int calls{};
        auto const rule =
            make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, CountingRule{calls, true});
        Issues issues;

        rule.apply(TestComponent::name, context, issues, 0);
        rule.apply(TestComponent::name, context, issues, 1);
        rule.apply(TestComponent::name, context, issues, 2);

        CHECK(calls == 3);
        REQUIRE(issues.size() == 2);
        CHECK(issues[0].ids == std::vector<ID>{41, 42});
        CHECK(issues[1].ids == std::vector<ID>{41});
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
