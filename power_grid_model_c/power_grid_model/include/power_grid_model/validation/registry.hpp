// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "issues.hpp"
#include "rules.hpp"

#include "../auxiliary/meta_data.hpp"
#include "../common/common.hpp"
#include "../common/exception.hpp"

#include <format>
#include <functional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace power_grid_model::validation {

struct ValidationContext;

class ValidationRuleMetadataError : public PowerGridError {
  public:
    explicit ValidationRuleMetadataError(std::string message) : PowerGridError{std::move(message)} {}
};

struct RuleDefinition {
    RuleCode code;
    std::vector<std::string_view> fields;
    std::function<void(std::string_view component, ValidationContext const&, Issues&, Idx)> apply;
};

struct ComponentRules {
    std::string_view component;
    std::vector<RuleDefinition> input_rules;
    std::vector<RuleDefinition> batch_rules;
};

using ValidationRegistry = std::vector<ComponentRules>;

namespace detail {

inline meta_data::MetaComponent const* find_meta_component(meta_data::MetaDataset const& dataset,
                                                           std::string_view component_name) {
    auto const found = std::ranges::find(dataset.components, component_name, &meta_data::MetaComponent::name);
    return found == dataset.components.end() ? nullptr : &*found;
}

inline void validate_rule_fields(meta_data::MetaComponent const& component, RuleDefinition const& rule) {
    if (rule.fields.empty()) {
        throw ValidationRuleMetadataError{"Validation registry contains a rule without fields\n"};
    }
    for (auto const field : rule.fields) {
        if (!component.has_attribute(field)) {
            throw ValidationRuleMetadataError{std::format(
                "Validation rule for component '{}' references unknown field '{}'\n", component.name, field)};
        }
    }
}

[[nodiscard]] inline bool validate_registry(ValidationRegistry const& registry,
                                            meta_data::MetaDataset const& input_dataset,
                                            meta_data::MetaDataset const* update_dataset = nullptr) {
    for (auto const& component_rules : registry) {
        auto const* input_component = find_meta_component(input_dataset, component_rules.component);
        if (input_component == nullptr) {
            throw ValidationRuleMetadataError{std::format(
                "Validation registry references unknown input component '{}'\n", component_rules.component)};
        }
        for (auto const& rule : component_rules.input_rules) {
            if (!rule.apply) {
                throw ValidationRuleMetadataError{"Validation registry contains a rule without an apply function\n"};
            }
            validate_rule_fields(*input_component, rule);
        }

        if (update_dataset == nullptr) {
            continue;
        }
        auto const* update_component = find_meta_component(*update_dataset, component_rules.component);
        if (!component_rules.batch_rules.empty() && update_component == nullptr) {
            throw ValidationRuleMetadataError{std::format(
                "Validation registry references unknown update component '{}'\n", component_rules.component)};
        }
        for (auto const& rule : component_rules.batch_rules) {
            if (!rule.apply) {
                throw ValidationRuleMetadataError{"Validation registry contains a rule without an apply function\n"};
            }
            validate_rule_fields(*input_component, rule);
            validate_rule_fields(*update_component, rule);
        }
    }
    return true;
}

} // namespace detail

} // namespace power_grid_model::validation
