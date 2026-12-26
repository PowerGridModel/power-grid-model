// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../../auxiliary/input.hpp"
#include "../../auxiliary/update.hpp"
#include "../context.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"
#include "../specialized_rules.hpp"

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {

inline ComponentRules const& voltage_regulator_rule_table() {
    using namespace std::string_view_literals;
    using ConditionalValidationType::only_power_flow;

    static constexpr std::array regulated_objects{"sym_gen"sv, "asym_gen"sv, "sym_load"sv, "asym_load"sv};
    static ComponentRules const component_rules{
        .component = "voltage_regulator",
        .input_rules =
            {make_input_rule(typed_field<decltype(VoltageRegulatorInput::regulated_object)>("regulated_object"),
                             rules::is_required),
             make_valid_id_rule(typed_field<decltype(VoltageRegulatorInput::regulated_object)>("regulated_object"),
                                regulated_objects),
             make_unique_field_rule(typed_field<decltype(VoltageRegulatorInput::regulated_object)>("regulated_object")),
             make_input_rule(typed_field<decltype(VoltageRegulatorInput::status)>("status"), rules::is_required),
             make_input_rule(typed_field<decltype(VoltageRegulatorInput::status)>("status"), rules::is_boolean),
             make_input_rule(typed_field<decltype(VoltageRegulatorInput::u_ref)>("u_ref"), rules::is_required,
                             only_power_flow),
             make_input_rule(typed_field<decltype(VoltageRegulatorInput::u_ref)>("u_ref"), rules::is_finite),
             make_input_rule(typed_field<decltype(VoltageRegulatorInput::u_ref)>("u_ref"), rules::is_greater_than_zero),
             make_input_rule(typed_field<decltype(VoltageRegulatorInput::q_min)>("q_min"), rules::is_finite),
             make_input_rule(typed_field<decltype(VoltageRegulatorInput::q_max)>("q_max"), rules::is_finite),
             make_input_rule(std::tuple{typed_field<decltype(VoltageRegulatorInput::q_max)>("q_max"),
                                        typed_field<decltype(VoltageRegulatorInput::q_min)>("q_min")},
                             rules::is_greater_or_equal),
             make_voltage_regulator_target_const_pq_rule(
                 typed_field<decltype(VoltageRegulatorInput::regulated_object)>("regulated_object")),
             specialized::make_voltage_regulator_u_ref_rule()},
        .batch_rules = {
            make_update_rule(typed_field<decltype(VoltageRegulatorUpdate::status)>("status"), rules::is_boolean),
            make_update_rule(typed_field<decltype(VoltageRegulatorUpdate::u_ref)>("u_ref"), rules::is_finite),
            make_update_rule(typed_field<decltype(VoltageRegulatorUpdate::u_ref)>("u_ref"),
                             rules::is_greater_than_zero),
            make_update_rule(typed_field<decltype(VoltageRegulatorUpdate::q_min)>("q_min"), rules::is_finite),
            make_update_rule(typed_field<decltype(VoltageRegulatorUpdate::q_max)>("q_max"), rules::is_finite),
            make_update_rule(std::tuple{typed_field<decltype(VoltageRegulatorInput::q_max)>("q_max"),
                                        typed_field<decltype(VoltageRegulatorInput::q_min)>("q_min")},
                             rules::is_greater_or_equal),
            specialized::make_voltage_regulator_u_ref_rule()}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
