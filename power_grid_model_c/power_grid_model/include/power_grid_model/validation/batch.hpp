// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "context.hpp"
#include "dataset.hpp"
#include "input.hpp"
#include "issues.hpp"
#include "options.hpp"
#include "registry.hpp"
#include "rule_adapters.hpp"

#include "../auxiliary/dataset.hpp"
#include "../common/common.hpp"
#include "../common/counting_iterator.hpp"
#include "../common/typing.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <ranges>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace power_grid_model::validation::detail {
using FieldToIds = std::unordered_map<std::string, std::unordered_set<ID>>;
using ComponentFieldToIds = std::unordered_map<std::string, FieldToIds>;

inline bool has_nan_value(meta_data::ConstAttributeView const& view, Idx position) {
    assert(view.meta_attribute != nullptr);
    return meta_data::ctype_func_selector(view.meta_attribute->ctype, [&view, position]<class T> {
        return any_nan(view.template get_value_unchecked<T>(narrow_cast<std::size_t>(position)));
    });
}

inline void intersect_updated_ids(ConstDataset const& update_dataset, std::string_view component, Idx scenario,
                                  FieldToIds& field_ids, auto const& input_ids, auto const& update_ids,
                                  bool has_explicit_ids) {
    for (auto& [field, candidate_ids] : field_ids) {
        if (candidate_ids.empty()) {
            continue;
        }
        auto const attribute = meta_data::get_attribute_view(update_dataset, component, field, scenario);
        if (attribute.empty()) {
            candidate_ids.clear();
            continue;
        }

        assert(narrow_cast<std::size_t>(attribute.size) == (has_explicit_ids ? update_ids.size() : input_ids.size()));
        std::unordered_set<ID> scenario_ids;
        scenario_ids.reserve(std::min(candidate_ids.size(), narrow_cast<std::size_t>(attribute.size)));
        for (auto const position : IdxRange{attribute.size}) {
            if (has_nan_value(attribute, position)) {
                continue;
            }
            ID const id = has_explicit_ids ? update_ids[position] : input_ids[position];
            if (!is_nan(id) && candidate_ids.contains(id)) {
                scenario_ids.insert(id);
            }
        }
        std::erase_if(candidate_ids, [&scenario_ids](ID id) { return !scenario_ids.contains(id); });
    }
}

inline void collect_missing_update_ids(ValidationContext const& context, Issues& issues, std::string_view component,
                                       auto const& update_ids) {
    auto missing_ids =
        update_ids | std::views::filter([&context, component](ID id) {
            if (is_nan(id)) {
                return false;
            }
            auto const found = context.id_to_component_element_map.find(id);
            return found == context.id_to_component_element_map.end() || found->second.component_type != component;
        }) |
        std::ranges::to<std::vector<ID>>();
    add_issue(issues, RuleCode::id_not_in_dataset, component, "id", std::move(missing_ids));
}

inline ComponentFieldToIds scan_batch_updates(ValidationContext const& context, std::vector<Issues>& batch_issues) {
    auto const& update_dataset = context.get_update();
    auto const& input_dataset = context.get_input();
    ComponentFieldToIds always_updated_ids;
    for (auto const [component_idx, component_info] : enumerate(update_dataset.get_description().component_info)) {
        auto const component = std::string_view{component_info.component->name};
        auto const input_ids = meta_data::get_component_ids_view(input_dataset, component);
        auto& field_ids = always_updated_ids[std::string{component}];
        for (auto const& attribute : component_info.component->attributes) {
            auto const field = std::string_view{attribute.name};
            if (field != "id") {
                field_ids[std::string{field}].insert(input_ids.begin(), input_ids.end());
            }
        }

        for (auto const scenario : IdxRange{update_dataset.batch_size()}) {
            auto const update_ids = meta_data::get_component_ids_view(update_dataset, component, scenario);
            bool const has_explicit_ids = std::ranges::any_of(update_ids, [](ID id) { return !is_nan(id); });
            std::size_t const update_row_count = narrow_cast<std::size_t>(
                update_dataset.get_component_scenario_size(static_cast<Idx>(component_idx), scenario));

            if (update_row_count != 0 && !has_explicit_ids && update_row_count != input_ids.size()) {
                add_issue(batch_issues[scenario], RuleCode::invalid_id_mode, component, "id",
                          input_ids | std::ranges::to<std::vector<ID>>());
                for (auto& ids : field_ids | std::views::values) {
                    ids.clear();
                }
                continue;
            }

            collect_missing_update_ids(context, batch_issues[scenario], component, update_ids);
            intersect_updated_ids(update_dataset, component, scenario, field_ids, input_ids, update_ids,
                                  has_explicit_ids);
        }
    }
    return always_updated_ids;
}

inline void remove_always_updated_input_issues(Issues& input_issues, ComponentFieldToIds const& always_updated_ids) {
    std::erase_if(input_issues, [&always_updated_ids](ValidationIssue& issue) {
        auto const component = always_updated_ids.find(issue.component);
        if (component != always_updated_ids.end()) {
            std::erase_if(issue.ids, [&component, &issue](ID id) {
                return std::ranges::any_of(issue.fields, [&component, id](std::string const& field) {
                    auto const found = component->second.find(field);
                    return found != component->second.end() && found->second.contains(id);
                });
            });
        }
        return issue.ids.empty() && issue.qualified_objects.empty();
    });
}

inline ValidationReport report_issues(Issues input_issues, std::vector<Issues> batch_issues) {
    ValidationReport report{.is_batch = true, .scopes = {}};

    if (!input_issues.empty()) {
        report.scopes.emplace_back(na_Idx, std::move(input_issues));
    }

    for (auto&& [idx, issues] : enumerate(batch_issues)) {
        if (!issues.empty()) {
            report.scopes.emplace_back(idx, std::move(issues));
        }
    }

    report.is_valid = report.scopes.empty();
    return report;
}

inline ValidationReport validate_batch_with_registry(ConstDataset const& input_dataset,
                                                     ConstDataset const& update_dataset,
                                                     DataValidatorOptions const& options,
                                                     ValidationRegistry const& registry) {
    validate_batch_dataset_type(input_dataset, update_dataset);
    Idx const batch_size = update_dataset.batch_size();
    if (batch_size == Idx{0}) {
        return report_issues({}, {});
    }

    ValidationContext context{.input = input_dataset, .update = update_dataset, .options = options};
    Issues input_issues;
    std::vector<Issues> batch_issues(narrow_cast<std::size_t>(batch_size));

    collect_input_issues(context, input_issues, registry);
    auto const always_updated_ids = scan_batch_updates(context, batch_issues);

    // batch unary rules sweep
    for (auto const& component_rules : registry) {
        std::string_view const component_name = component_rules.component;
        if (component_rules.batch_rules.empty() || (!should_validate_component(input_dataset, component_name) &&
                                                    !should_validate_component(update_dataset, component_name, true))) {
            continue;
        }

        for (auto const scenario_idx : IdxRange{batch_size}) {
            auto& issues = batch_issues[scenario_idx];
            for (auto const& rule : component_rules.batch_rules) {
                if (!context.is_applicable(rule.condition)) {
                    continue;
                }
                rule.apply(component_name, context, issues, scenario_idx);
            }
        }
    }

    remove_always_updated_input_issues(input_issues, always_updated_ids);
    return report_issues(std::move(input_issues), std::move(batch_issues));
}

} // namespace power_grid_model::validation::detail
