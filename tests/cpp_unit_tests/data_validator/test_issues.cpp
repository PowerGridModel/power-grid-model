// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include <power_grid_model/validation/issues.hpp>
#include <power_grid_model/validation/report_json.hpp>

#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/exception.hpp>

#include <doctest/doctest.h>

#include <string>
#include <string_view>
#include <vector>

TEST_CASE("Validation issues and reports") {
    using namespace power_grid_model::validation;

    SUBCASE("issue JSON serializes stable rule names") {
        CHECK(std::string_view{to_string(RuleCode::missing_value)} == "missing_value");
        CHECK(std::string_view{to_string(RuleCode::infinity)} == "infinity");
        CHECK(std::string_view{to_string(RuleCode::not_greater_than_zero)} == "not_greater_than_zero");
        CHECK(std::string_view{to_string(RuleCode::not_less_than_one)} == "not_less_than_one");
        CHECK(std::string_view{to_string(RuleCode::not_less_than_or_equal_to)} == "not_less_than_or_equal_to");
        CHECK(std::string_view{to_string(RuleCode::not_greater_than_or_equal_to_zero)} ==
              "not_greater_than_or_equal_to_zero");
        CHECK(std::string_view{to_string(RuleCode::not_in_inclusive_range)} == "not_in_inclusive_range");
        CHECK(std::string_view{to_string(RuleCode::not_between)} == "not_between");
        CHECK(std::string_view{to_string(RuleCode::not_valid_enum)} == "not_valid_enum");
        CHECK(std::string_view{to_string(RuleCode::not_greater_or_equal)} == "not_greater_or_equal");
        CHECK(std::string_view{to_string(RuleCode::not_boolean)} == "not_boolean");
        CHECK(std::string_view{to_string(RuleCode::id_not_in_dataset)} == "id_not_in_dataset");
        CHECK(std::string_view{to_string(RuleCode::invalid_id_mode)} == "invalid_id_mode");
        CHECK(std::string_view{to_string(RuleCode::same_value)} == "same_value");
        CHECK(std::string_view{to_string(RuleCode::two_values_zero)} == "two_values_zero");
        CHECK(std::string_view{to_string(RuleCode::multi_field_validation)} == "multi_field_validation");
        CHECK(std::string_view{to_string(RuleCode::pq_sigma_pair)} == "pq_sigma_pair");
        CHECK(std::string_view{to_string(RuleCode::transformer_clock)} == "transformer_clock");
        CHECK(std::string_view{to_string(RuleCode::fault_phase)} == "fault_phase");
        CHECK(std::string_view{to_string(RuleCode::mixed_current_angle_measurement_type)} ==
              "mixed_current_angle_measurement_type");
        CHECK(std::string_view{to_string(RuleCode::mixed_power_current_sensor)} == "mixed_power_current_sensor");
        CHECK(std::string_view{to_string(RuleCode::missing_voltage_angle_measurement)} ==
              "missing_voltage_angle_measurement");
        CHECK(std::string_view{to_string(RuleCode::invalid_voltage_regulation)} == "invalid_voltage_regulation");
        CHECK(std::string_view{to_string(RuleCode::unsupported_measured_terminal_type)} ==
              "unsupported_measured_terminal_type");
        CHECK(std::string_view{to_string(RuleCode::invalid_associated_enum_value)} == "invalid_associated_enum_value");
        CHECK_THROWS_AS(to_string(static_cast<RuleCode>(255)), power_grid_model::BadInternalEnumValueError);
    }

    SUBCASE("report validity follows scope issues") {
        ValidationReport report;
        CHECK_FALSE(report.valid());

        report.scopes.push_back({.scenario = 0,
                                 .issues = {{.rule = RuleCode::missing_value,
                                             .component = "node",
                                             .ids = {1},
                                             .fields = {"u_rated"},
                                             .reference = {},
                                             .qualified_fields = {},
                                             .qualified_objects = {}}}});
        CHECK_FALSE(report.valid());
    }

    SUBCASE("an issue with no IDs leaves the issue list unchanged") {
        Issues issues;
        add_issue(issues, RuleCode::missing_value, "node", "u_rated");

        CHECK(issues.empty());
    }

    SUBCASE("an issue from its rule code preserves the rule code") {
        Issues issues;
        add_issue(issues, RuleCode::not_boolean, "line", "from_status", {4});

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::not_boolean);
        CHECK(issues.front().component == "line");
        CHECK(issues.front().fields == std::vector<std::string>{"from_status"});

        CHECK(to_json(issues.front())["field"] == "from_status");
        CHECK_FALSE(to_json(issues.front()).contains("fields"));
    }

    SUBCASE("issues preserve report fields and append order") {
        Issues issues;
        add_issue(issues, RuleCode::missing_value, "node", "u_rated", {3, 7});
        add_issue(issues, RuleCode::infinity, "line", "r1", {9});

        REQUIRE(issues.size() == 2);
        CHECK(issues[0].rule == RuleCode::missing_value);
        CHECK(issues[0].component == "node");
        CHECK(issues[0].fields == std::vector<std::string>{"u_rated"});
        CHECK(issues[0].ids == std::vector<power_grid_model::ID>{3, 7});
        CHECK(issues[1].rule == RuleCode::infinity);
        CHECK(issues[1].component == "line");
        CHECK(issues[1].fields == std::vector<std::string>{"r1"});
        CHECK(issues[1].ids == std::vector<power_grid_model::ID>{9});
    }

    SUBCASE("comparison issues serialize reference metadata") {
        Issues issues;
        add_comparison_issue(issues, RuleCode::not_greater_or_equal, "transformer", "uk", "pk/sn", {8});

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().fields == std::vector<std::string>{"uk"});
        CHECK(issues.front().reference == "pk/sn");
        CHECK(to_json(issues.front())["details"]["ref_value"] == "pk/sn");
    }

    SUBCASE("multi-field issues serialize fields instead of field") {
        Issues issues;
        add_issue(issues, RuleCode::pq_sigma_pair, "sym_power_sensor",
                  std::vector<std::string_view>{"p_sigma", "q_sigma"}, {2, 5});

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().fields == std::vector<std::string>{"p_sigma", "q_sigma"});

        auto const json = to_json(issues.front());
        CHECK_FALSE(json.contains("field"));
        CHECK(json["fields"] == std::vector<std::string>{"p_sigma", "q_sigma"});
        CHECK(json["ids"] == std::vector<power_grid_model::ID>{2, 5});
    }

    SUBCASE("cross-component issues serialize qualified fields and objects") {
        Issues issues;
        add_cross_component_issue(
            issues, RuleCode::mixed_power_current_sensor,
            {{.component = "sym_power_sensor", .field = "measured_object"},
             {.component = "sym_current_sensor", .field = "measured_terminal_type"}},
            {{.component = "sym_power_sensor", .id = 2}, {.component = "sym_current_sensor", .id = 5}});

        REQUIRE(issues.size() == 1);
        auto const json = to_json(issues.front());
        CHECK(json["component"] == std::vector<std::string>{"sym_power_sensor", "sym_current_sensor"});
        CHECK(json["fields"][0]["component"] == "sym_power_sensor");
        CHECK(json["objects"][1]["id"] == 5);
        CHECK_FALSE(json.contains("ids"));
    }
}
