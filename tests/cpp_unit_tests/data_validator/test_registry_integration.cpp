// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include <power_grid_model/validation/registration.hpp>
#include <power_grid_model/validation/registry.hpp>

#include <power_grid_model/auxiliary/dataset.hpp>
#include <power_grid_model/auxiliary/meta_data_gen.hpp>
#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/enum.hpp>
#include <power_grid_model/validation/context.hpp>
#include <power_grid_model/validation/issues.hpp>

#include <doctest/doctest.h>

#include <algorithm>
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
        CHECK(registered_components.size() == registry.size());
    }

    SUBCASE("rules have valid and unique fields") {
        auto const& input_meta = meta_data.get_dataset("input");
        auto const& registry = default_registry();
        std::set<std::tuple<std::string_view, bool, RuleCode, std::vector<std::string_view>>> registered_rules;

        for (auto const& component_rules : registry) {
            auto const& component = input_meta.get_component(component_rules.component);
            auto check_rules = [&component, &component_rules, &registered_rules](auto const& rules, bool is_batch) {
                for (auto const& rule : rules) {
                    CHECK(static_cast<bool>(rule.apply));
                    REQUIRE_FALSE(rule.fields.empty());
                    CHECK(registered_rules.emplace(component_rules.component, is_batch, rule.code, rule.fields).second);
                    std::set<std::string_view> registered_rule_fields;
                    for (auto const& field : rule.fields) {
                        CHECK(component.has_attribute(field));
                        CHECK(registered_rule_fields.emplace(field).second);
                    }
                }
            };
            check_rules(component_rules.input_rules, false);
            check_rules(component_rules.batch_rules, true);
        }
    }

    SUBCASE("metadata fields have terminology-conformant rules") {
        auto const& input_meta = meta_data.get_dataset("input");
        auto const& update_meta = meta_data.get_dataset("update");
        auto const& registry = default_registry();

        auto const has_rule = [](std::vector<RuleDefinition> const& rules, RuleCode code, std::string_view field) {
            return std::ranges::any_of(rules, [code, field](RuleDefinition const& rule) {
                return rule.code == code && rule.fields == std::vector<std::string_view>{field};
            });
        };
        auto const has_any_rule = [](std::vector<RuleDefinition> const& rules, std::string_view field) {
            return std::ranges::any_of(
                rules, [field](RuleDefinition const& rule) { return std::ranges::contains(rule.fields, field); });
        };

        for (auto const& component_rules : registry) {
            auto const& component = input_meta.get_component(component_rules.component);
            CAPTURE(component.name);
            for (auto const& attribute : component.attributes) {
                std::string_view const field{attribute.name};
                CAPTURE(field);
                if (field == "id") {
                    continue;
                }
                CHECK(has_any_rule(component_rules.input_rules, field));

                if (field.contains("node") || field.ends_with("_object")) {
                    CHECK(has_rule(component_rules.input_rules, RuleCode::missing_value, field));
                }
                if (field.contains("node") || field.ends_with("_object")) {
                    CHECK(has_rule(component_rules.input_rules, RuleCode::invalid_id, field));
                }
                if (field.contains("status")) {
                    CHECK(has_rule(component_rules.input_rules, RuleCode::not_boolean, field));
                }
                if (field == "type" || field.ends_with("_type") || field.ends_with("_side") ||
                    field.contains("winding") || field.ends_with("_phase")) {
                    CHECK(has_rule(component_rules.input_rules, RuleCode::not_valid_enum, field));
                }
                if (field.ends_with("_sigma")) {
                    CHECK(has_rule(component_rules.input_rules, RuleCode::not_greater_than_zero, field));
                }
                if (field.ends_with("_measured") || field.ends_with("_specified")) {
                    CHECK(has_rule(component_rules.input_rules, RuleCode::infinity, field));
                }
            }

            auto const& update_component = update_meta.get_component(component_rules.component);
            for (auto const& attribute : update_component.attributes) {
                std::string_view const field{attribute.name};
                if (field == "id") {
                    continue;
                }
                CAPTURE(field);
                CHECK(has_any_rule(component_rules.batch_rules, field));

                if (field.contains("node") || field.ends_with("_object")) {
                    CHECK(has_rule(component_rules.batch_rules, RuleCode::invalid_id, field));
                }
                if (field.contains("status")) {
                    CHECK(has_rule(component_rules.batch_rules, RuleCode::not_boolean, field));
                }
                if (field == "type" || field.ends_with("_type") || field.ends_with("_side") ||
                    field.contains("winding") || field.ends_with("_phase")) {
                    CHECK(has_rule(component_rules.batch_rules, RuleCode::not_valid_enum, field));
                }
                if (field.ends_with("_sigma")) {
                    CHECK(has_rule(component_rules.batch_rules, RuleCode::not_greater_than_zero, field));
                }
                if (field.ends_with("_measured") || field.ends_with("_specified")) {
                    CHECK(has_rule(component_rules.batch_rules, RuleCode::infinity, field));
                }
            }
        }
    }

    SUBCASE("rule adapters accept empty component buffers") {
        ConstDataset input{false, 1, "input", meta_data};
        ConstDataset update{true, 1, "update", meta_data};
        for (auto const& component_rules : default_registry()) {
            input.add_buffer(component_rules.component, 0, 0, nullptr, nullptr);
            update.add_buffer(component_rules.component, 0, 0, nullptr, nullptr);
        }

        ValidationContext const context{.input = input,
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
}
