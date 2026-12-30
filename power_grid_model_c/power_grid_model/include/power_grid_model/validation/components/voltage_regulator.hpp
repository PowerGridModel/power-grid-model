// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../context.hpp"
#include "../fields/input.hpp"
#include "../fields/update.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"
#include "../specialized_rules.hpp"

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {

inline ComponentRules const& voltage_regulator_rule_table() {
    using input = fields<VoltageRegulatorInput>;
    using update = fields<VoltageRegulatorUpdate>;
    using namespace std::string_view_literals;
    using ConditionalValidationType::only_power_flow;

    static constexpr std::array regulated_objects{"sym_gen"sv, "asym_gen"sv, "sym_load"sv, "asym_load"sv};
    static ComponentRules const component_rules{
        .component = "voltage_regulator",
        .input_rules = {make_input_rule(input::regulated_object, rules::is_required),
                        make_valid_id_rule(input::regulated_object, regulated_objects),
                        make_unique_field_rule(input::regulated_object),
                        make_input_rule(input::status, rules::is_required),
                        make_input_rule(input::status, rules::is_boolean),
                        make_input_rule(input::u_ref, rules::is_required, only_power_flow),
                        make_input_rule(input::u_ref, rules::is_finite),
                        make_input_rule(input::u_ref, rules::is_greater_than_zero),
                        make_input_rule(input::q_min, rules::is_finite),
                        make_input_rule(input::q_max, rules::is_finite),
                        make_input_rule(std::tuple{input::q_max, input::q_min}, rules::is_greater_or_equal),
                        make_voltage_regulator_target_const_pq_rule(input::regulated_object),
                        specialized::make_voltage_regulator_u_ref_rule()},
        .batch_rules = {
            make_update_rule(update::status, rules::is_boolean), make_update_rule(update::u_ref, rules::is_finite),
            make_update_rule(update::u_ref, rules::is_greater_than_zero),
            make_update_rule(update::q_min, rules::is_finite), make_update_rule(update::q_max, rules::is_finite),
            make_update_rule(std::tuple{input::q_max, input::q_min}, rules::is_greater_or_equal),
            specialized::make_voltage_regulator_u_ref_rule()}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
