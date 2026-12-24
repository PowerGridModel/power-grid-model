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

namespace power_grid_model::validation::components {

inline ComponentRules const& voltage_regulator_rule_table() {
    using ConditionalValidationType::only_power_flow;

    static ComponentRules const component_rules{
        .component = "voltage_regulator",
        .input_rules =
            {make_unary_rule(typed_field<decltype(VoltageRegulatorInput::regulated_object)>("regulated_object"),
                             rules::is_required),
             make_unary_rule(typed_field<decltype(VoltageRegulatorInput::status)>("status"), rules::is_required),
             make_unary_rule(typed_field<decltype(VoltageRegulatorInput::status)>("status"), rules::is_boolean),
             make_unary_rule(typed_field<decltype(VoltageRegulatorInput::u_ref)>("u_ref"), rules::is_required,
                             only_power_flow),
             make_unary_rule(typed_field<decltype(VoltageRegulatorInput::u_ref)>("u_ref"), rules::is_finite),
             make_unary_rule(typed_field<decltype(VoltageRegulatorInput::u_ref)>("u_ref"), rules::is_greater_than_zero),
             make_unary_rule(typed_field<decltype(VoltageRegulatorInput::q_min)>("q_min"), rules::is_finite),
             make_unary_rule(typed_field<decltype(VoltageRegulatorInput::q_max)>("q_max"), rules::is_finite),
             make_greater_or_equal_rule(typed_field<decltype(VoltageRegulatorInput::q_max)>("q_max"),
                                        typed_field<decltype(VoltageRegulatorInput::q_min)>("q_min")),
             specialized::make_voltage_regulator_target_type_rule(), specialized::make_voltage_regulator_u_ref_rule()},
        .batch_rules = {
            make_update_unary_rule(typed_field<decltype(VoltageRegulatorUpdate::status)>("status"), rules::is_boolean),
            make_update_unary_rule(typed_field<decltype(VoltageRegulatorUpdate::u_ref)>("u_ref"), rules::is_finite),
            make_update_unary_rule(typed_field<decltype(VoltageRegulatorUpdate::u_ref)>("u_ref"),
                                   rules::is_greater_than_zero),
            make_update_unary_rule(typed_field<decltype(VoltageRegulatorUpdate::q_min)>("q_min"), rules::is_finite),
            make_update_unary_rule(typed_field<decltype(VoltageRegulatorUpdate::q_max)>("q_max"), rules::is_finite),
            make_update_greater_or_equal_rule(typed_field<decltype(VoltageRegulatorInput::q_max)>("q_max"),
                                              typed_field<decltype(VoltageRegulatorInput::q_min)>("q_min")),
            specialized::make_voltage_regulator_target_type_rule(), specialized::make_voltage_regulator_u_ref_rule()}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
