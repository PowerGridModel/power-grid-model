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
#include <cstddef>
#include <ranges>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace power_grid_model::validation::detail {
inline bool is_nan_value(meta_data::ConstAttributeView const& view, Idx position) {
    assert(view.meta_attribute != nullptr);
    return meta_data::ctype_func_selector(view.meta_attribute->ctype, [&view, position]<class T> {
        auto const ptr = view.first + position * view.stride;
        return is_nan(*reinterpret_cast<T const*>(ptr));
    });
}

inline std::unordered_set<ID> updated_ids(ConstDataset const& input_dataset, ConstDataset const& update_dataset,
                                          std::string_view component, std::string_view field, Idx scenario,
                                          std::unordered_set<ID> const& candidate_ids) {
    auto const attribute_view = meta_data::get_attribute_view(update_dataset, component, field, scenario);
    if (attribute_view.size == 0) {
        return {};
    }

    auto const update_ids = meta_data::get_component_ids_view(update_dataset, component, scenario);
    bool const has_optional_ids =
        update_ids.empty() || std::ranges::all_of(update_ids, [](ID id) { return is_nan(id); });
    auto const input_ids = meta_data::get_component_ids_view(input_dataset, component);
    if (has_optional_ids) {
        assert(attribute_view.size == narrow_cast<Idx>(input_ids.size()));
    } else {
        assert(attribute_view.size == narrow_cast<Idx>(update_ids.size()));
    }

    std::unordered_set<ID> result;
    result.reserve(std::min(candidate_ids.size(), narrow_cast<std::size_t>(attribute_view.size)));
    for (auto const position : IdxRange{attribute_view.size}) {
        if (is_nan_value(attribute_view, position)) {
            continue;
        }

        ID const id = has_optional_ids ? input_ids[position] : update_ids[position];
        if (!is_nan(id) && candidate_ids.contains(id)) {
            result.insert(id);
        }
    }
    return result;
}

inline void remove_fully_updated_input_issues(Issues& input_issues, ConstDataset const& input_dataset,
                                              ConstDataset const& update_dataset) {
    using ComponentFieldToIDs =
        std::unordered_map<std::string_view, std::unordered_map<std::string_view, std::unordered_set<ID>>>;

    ComponentFieldToIDs remaining_ids;
    auto const& update_meta = update_dataset.dataset();
    for (auto const& issue : input_issues) {
        if (issue.field == "id" || !update_meta.get_component(issue.component).has_attribute(issue.field)) {
            continue;
        }
        auto& ids = remaining_ids[issue.component][issue.field];
        ids.insert(issue.ids.begin(), issue.ids.end());
    }

    for (auto& [component, field_to_ids] : remaining_ids) {
        for (auto& [field, ids] : field_to_ids) {
            for (auto const scenario : IdxRange{update_dataset.batch_size()}) {
                if (ids.empty()) {
                    break;
                }
                auto const scenario_ids = updated_ids(input_dataset, update_dataset, component, field, scenario, ids);
                std::erase_if(ids, [&scenario_ids](ID id) { return !scenario_ids.contains(id); });
            }
        }
    }

    for (auto& issue : input_issues) {
        auto const component_it = remaining_ids.find(issue.component);
        if (component_it == remaining_ids.end()) {
            continue;
        }
        auto const field_it = component_it->second.find(issue.field);
        if (field_it != component_it->second.end()) {
            std::erase_if(issue.ids, [&field_it](ID id) { return field_it->second.contains(id); });
        }
    }
    std::erase_if(input_issues, [](ValidationIssue const& issue) { return issue.ids.empty(); });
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

    // batch unary rules sweep
    for (auto const& component_rules : registry) {
        std::string_view const component_name = component_rules.component;
        // TODO(figueroa1395): validate optional update IDs in the dedicated ID-checking rules.
        if (component_rules.batch_rules.empty() || !should_validate_component(update_dataset, component_name, true)) {
            continue;
        }

        for (auto const scenario_idx : IdxRange{batch_size}) {
            auto& issues = batch_issues[scenario_idx];
            for (auto const& rule : component_rules.batch_rules) {
                rule.apply(component_name, context, issues, scenario_idx);
            }
        }
    }

    remove_fully_updated_input_issues(input_issues, input_dataset, update_dataset);
    return report_issues(std::move(input_issues), std::move(batch_issues));
}

} // namespace power_grid_model::validation::detail
