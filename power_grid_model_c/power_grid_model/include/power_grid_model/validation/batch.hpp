// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "context.hpp"
#include "dataset.hpp"
#include "issues.hpp"
#include "options.hpp"
#include "registry.hpp"
#include "rule_adapters.hpp"

#include "../auxiliary/dataset.hpp"
#include "../common/common.hpp"
#include "../common/counting_iterator.hpp"
#include "../common/typing.hpp"

#include <cstddef>
#include <string_view>
#include <utility>
#include <vector>

namespace power_grid_model::validation::detail {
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

    // input IDs sweep
    check_input_ids(context, input_issues);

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

    // final input sweep
    for (auto const& component_rules : registry) {
        std::string_view const component_name = component_rules.component;
        if (component_rules.batch_rules.empty() || !should_validate_component(input_dataset, component_name)) {
            continue;
        }
        for (auto const& rule : component_rules.input_rules) {
            rule.apply(component_name, context, input_issues, na_Idx);
        }
    }

    return report_issues(std::move(input_issues), std::move(batch_issues));
}

} // namespace power_grid_model::validation::detail
