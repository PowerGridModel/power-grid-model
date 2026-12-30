// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "issues.hpp"
#include "rules.hpp"

#include "../common/exception.hpp"

#include <algorithm>
#include <cassert>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

namespace power_grid_model::validation {

constexpr std::string_view to_string(RuleCode rule) {
    using enum RuleCode;
    switch (rule) {
    case missing_value:
        return "missing_value";
    case infinity:
        return "infinity";
    case not_greater_than_zero:
        return "not_greater_than_zero";
    case not_less_than_one:
        return "not_less_than_one";
    case not_less_than_or_equal_to:
        return "not_less_than_or_equal_to";
    case not_greater_than_or_equal_to_zero:
        return "not_greater_than_or_equal_to_zero";
    case not_in_inclusive_range:
        return "not_in_inclusive_range";
    case not_between:
        return "not_between";
    case not_boolean:
        return "not_boolean";
    case not_valid_enum:
        return "not_valid_enum";
    case not_unique:
        return "not_unique";
    case not_greater_or_equal:
        return "not_greater_or_equal";
    case not_identical:
        return "not_identical";
    case same_value:
        return "same_value";
    case two_values_zero:
        return "two_values_zero";
    case multi_field_validation:
        return "multi_field_validation";
    case pq_sigma_pair:
        return "pq_sigma_pair";
    case transformer_clock:
        return "transformer_clock";
    case fault_phase:
        return "fault_phase";
    case mixed_current_angle_measurement_type:
        return "mixed_current_angle_measurement_type";
    case mixed_power_current_sensor:
        return "mixed_power_current_sensor";
    case missing_voltage_angle_measurement:
        return "missing_voltage_angle_measurement";
    case invalid_voltage_regulation:
        return "invalid_voltage_regulation";
    case invalid_id:
        return "invalid_id";
    case id_not_in_dataset:
        return "id_not_in_dataset";
    case invalid_id_mode:
        return "invalid_id_mode";
    case unsupported_measured_terminal_type:
        return "unsupported_measured_terminal_type";
    case invalid_associated_enum_value:
        return "invalid_associated_enum_value";
    default:
        throw BadInternalEnumValueError{"validation::to_string", rule};
    }
}

inline nlohmann::json to_json(ValidationIssue const& issue) {
    if (!issue.qualified_objects.empty()) {
        auto components = nlohmann::json::array();
        auto fields = nlohmann::json::array();
        auto objects = nlohmann::json::array();
        std::vector<std::string> seen_components;
        for (QualifiedField const& field : issue.qualified_fields) {
            fields.push_back({{"component", field.component}, {"field", field.field}});
            if (std::ranges::find(seen_components, field.component) == seen_components.end()) {
                seen_components.push_back(field.component);
                components.push_back(field.component);
            }
        }
        for (QualifiedObject const& object : issue.qualified_objects) {
            objects.push_back({{"component", object.component}, {"id", object.id}});
        }
        return {{"rule", std::string{to_string(issue.rule)}},
                {"component", std::move(components)},
                {"fields", std::move(fields)},
                {"objects", std::move(objects)}};
    }

    nlohmann::json result{
        {"rule", std::string{to_string(issue.rule)}}, {"component", issue.component}, {"ids", issue.ids}};
    assert(!issue.fields.empty());
    if (issue.fields.size() == 1) {
        result["field"] = issue.fields.front();
    } else {
        result["fields"] = issue.fields;
    }
    if (!issue.reference.empty()) {
        result["details"] = {{"ref_value", issue.reference}};
    }
    return result;
}

inline nlohmann::json to_json(ValidationScope const& scope) {
    nlohmann::json scenario = nullptr;
    if (scope.scenario != na_Idx) {
        scenario = scope.scenario;
    }

    auto issues = nlohmann::json::array();
    for (ValidationIssue const& issue : scope.issues) {
        issues.push_back(to_json(issue));
    }

    return {{"scenario", std::move(scenario)}, {"issues", std::move(issues)}};
}

inline std::string to_json_report(ValidationReport const& report) {
    auto scopes = nlohmann::json::array();
    for (ValidationScope const& scope : report.scopes) {
        scopes.push_back(to_json(scope));
    }

    auto const json_report = nlohmann::json{{"type", "validation_report"},
                                            {"version", "0.1"},
                                            {"is_batch", report.is_batch},
                                            {"valid", report.valid()},
                                            {"results", std::move(scopes)}};
    return json_report.dump(-1, ' ', false, nlohmann::json::error_handler_t::strict);
}

} // namespace power_grid_model::validation
