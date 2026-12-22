// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../common/common.hpp"

#include <cassert>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace power_grid_model::validation {

enum class RuleCode : std::uint8_t;

struct ValidationIssue {
    RuleCode rule;
    std::string component;
    std::vector<ID> ids;
    std::vector<std::string> fields;
};

using Issues = std::vector<ValidationIssue>;

struct ValidationScope {
    Idx scenario{na_Idx};
    Issues issues;
};

struct ValidationReport {
    bool is_batch{};
    bool is_valid{false};
    std::vector<ValidationScope> scopes;

    [[nodiscard]] bool valid() const noexcept { return is_valid; }
};

inline void add_issue(Issues& issues, RuleCode rule, std::string_view component,
                      std::vector<std::string_view> const& fields, std::vector<ID> ids = {}) {
    if (ids.empty()) {
        return;
    }
    assert(!fields.empty());
    std::vector<std::string> field_names;
    field_names.reserve(fields.size());
    for (std::string_view field : fields) {
        field_names.emplace_back(field);
    }
    issues.push_back(
        {.rule = rule, .component = std::string{component}, .ids = std::move(ids), .fields = std::move(field_names)});
}

inline void add_issue(Issues& issues, RuleCode rule, std::string_view component, std::string_view field,
                      std::vector<ID> ids = {}) {
    add_issue(issues, rule, component, std::vector<std::string_view>{field}, std::move(ids));
}

} // namespace power_grid_model::validation
