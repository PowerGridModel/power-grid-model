// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../common/common.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace power_grid_model::validation {

enum class RuleCode : std::uint8_t;

struct QualifiedField {
    std::string component;
    std::string field;
};

struct QualifiedObject {
    std::string component;
    ID id;
};

struct ValidationIssue {
    RuleCode rule;
    std::string component;
    std::vector<ID> ids;
    std::vector<std::string> fields;
    std::string reference;
    std::vector<QualifiedField> qualified_fields;
    std::vector<QualifiedObject> qualified_objects;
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
    issues.push_back({.rule = rule,
                      .component = std::string{component},
                      .ids = std::move(ids),
                      .fields = std::move(field_names),
                      .reference = {},
                      .qualified_fields = {},
                      .qualified_objects = {}});
}

inline void add_issue(Issues& issues, RuleCode rule, std::string_view component, std::string_view field,
                      std::vector<ID> ids = {}) {
    add_issue(issues, rule, component, std::vector<std::string_view>{field}, std::move(ids));
}

inline void add_comparison_issue(Issues& issues, RuleCode rule, std::string_view component, std::string_view field,
                                 std::string_view reference, std::vector<ID> ids = {}) {
    std::size_t const previous_size = issues.size();
    add_issue(issues, rule, component, field, std::move(ids));
    if (issues.size() != previous_size && !reference.empty()) {
        issues.back().reference = reference;
    }
}

inline void add_cross_component_issue(Issues& issues, RuleCode rule, std::vector<QualifiedField> qualified_fields,
                                      std::vector<QualifiedObject> qualified_objects) {
    if (qualified_objects.empty()) {
        return;
    }
    assert(qualified_fields.size() >= 2);
    issues.push_back({.rule = rule,
                      .component = {},
                      .ids = {},
                      .fields = {},
                      .reference = {},
                      .qualified_fields = std::move(qualified_fields),
                      .qualified_objects = std::move(qualified_objects)});
}

} // namespace power_grid_model::validation
