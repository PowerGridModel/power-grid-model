// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include <power_grid_model/validation/registration.hpp>
#include <power_grid_model/validation/registry.hpp>
#include <power_grid_model/validation/validation.hpp>

#include <power_grid_model/auxiliary/dataset.hpp>
#include <power_grid_model/auxiliary/meta_data_gen.hpp>
#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/enum.hpp>
#include <power_grid_model/validation/context.hpp>
#include <power_grid_model/validation/issues.hpp>

#include <doctest/doctest.h>

#include <ranges>
#include <set>
#include <string_view>
#include <tuple>
#include <vector>

TEST_CASE("Default validation registry") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;
    using meta_data::meta_data_gen::meta_data;

    SUBCASE("all components are registered") {
        auto const& input_meta = meta_data.get_dataset("input");
        auto const& registry = default_registry();

        auto const all_components =
            input_meta.components |
            std::views::transform([](auto const& component) -> std::string_view { return component.name; }) |
            std::ranges::to<std::set>();
        auto const registered_components = registry |
                                           std::views::transform([](auto const& component_rules) -> std::string_view {
                                               return component_rules.component;
                                           }) |
                                           std::ranges::to<std::set>();
        CHECK(registered_components == all_components);
    }

    SUBCASE("Full registry checks") {
        auto const& input_meta = meta_data.get_dataset("input");
        auto const& update_meta = meta_data.get_dataset("update");
        auto const& registry = default_registry();
        std::set<std::tuple<std::string_view, bool, RuleCode, std::vector<std::string_view>>> registered_rules;

        for (auto const& component_rules : registry) {
            auto check_rules = [&component_rules, &registered_rules](auto const& component, auto const& rules,
                                                                     bool is_batch) {
                for (auto const& rule : rules) {
                    CHECK(static_cast<bool>(rule.apply));
                    REQUIRE_FALSE(rule.fields.empty());
                    for (auto const& field : rule.fields) {
                        // Check if the field exists in the component
                        CHECK(component.has_attribute(field));
                    }
                    // Check for duplicate rules based on component, fields, input/batch, code
                    CHECK(registered_rules.emplace(component_rules.component, is_batch, rule.code, rule.fields).second);
                }
            };
            check_rules(input_meta.get_component(component_rules.component), component_rules.input_rules, false);
            check_rules(update_meta.get_component(component_rules.component), component_rules.batch_rules, true);
        }
    }

    SUBCASE("rule adapters accept empty component buffers") {
        ConstDataset input{false, 1, "input", meta_data};
        ConstDataset update{true, 1, "update", meta_data};
        for (auto const& component_rules : default_registry()) {
            input.add_buffer(component_rules.component, 0, 0, nullptr, nullptr);
            update.add_buffer(component_rules.component, 0, 0, nullptr, nullptr);
        }

        ValidationContext context{.input = input,
                                  .update = update,
                                  .options = {.calculation_type = CalculationType::power_flow,
                                              .calculation_symmetry = CalculationSymmetry::asymmetric}};
        Issues issues;

        for (auto const& component_rules : default_registry()) {
            std::string_view const component_name = component_rules.component;
            for (auto const& rule : component_rules.input_rules) {
                rule.apply(component_name, context, issues, na_Idx);
            }
            for (auto const& rule : component_rules.batch_rules) {
                rule.apply(component_name, context, issues, Idx{0});
            }
        }

        CHECK(issues.empty());
    }

    SUBCASE("every batch rule field has a matching input rule") {
        for (auto const& component_rules : default_registry()) {
            std::set<std::string_view> input_fields;
            for (auto const& rule : component_rules.input_rules) {
                input_fields.insert(rule.fields.begin(), rule.fields.end());
            }
            for (auto const& rule : component_rules.batch_rules) {
                for (auto const& field : rule.fields) {
                    CHECK(input_fields.contains(field));
                }
            }
        }
    }

    SUBCASE("validate_batch_data accepts empty component buffers for all registered components") {
        ConstDataset input{false, 1, "input", meta_data};
        ConstDataset update{true, 1, "update", meta_data};
        for (auto const& component_rules : default_registry()) {
            input.add_buffer(component_rules.component, 0, 0, nullptr, nullptr);
            update.add_buffer(component_rules.component, 0, 0, nullptr, nullptr);
        }

        auto const report = validate_batch_data(input, update, {});

        CHECK(report.is_batch);
        CHECK(report.valid());
        CHECK(report.scopes.empty());
    }
}
