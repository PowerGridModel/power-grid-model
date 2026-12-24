// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../../auxiliary/input.hpp"
#include "../../auxiliary/update.hpp"
#include "../../common/common.hpp"
#include "../../common/enum.hpp"
#include "../context.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"
#include "../specialized_rules.hpp"

#include <string_view>

namespace power_grid_model::validation::components {
namespace detail {
template <symmetry_tag sym> inline ComponentRules power_sensor_rule_table(std::string_view component) {
    using ConditionalValidationType::only_state_estimation;

    return ComponentRules{
        .component = component,
        .input_rules =
            {make_unary_rule(typed_field<decltype(PowerSensorInput<sym>::measured_object)>("measured_object"),
                             rules::is_required),
             make_unary_rule(
                 typed_field<decltype(PowerSensorInput<sym>::measured_terminal_type)>("measured_terminal_type"),
                 rules::is_required),
             make_unary_rule(
                 typed_field<decltype(PowerSensorInput<sym>::measured_terminal_type)>("measured_terminal_type"),
                 rules::is_enum<MeasuredTerminalType>),
             make_unary_rule(typed_field<decltype(PowerSensorInput<sym>::power_sigma)>("power_sigma"),
                             rules::is_greater_than_zero),
             make_unary_rule(typed_field<decltype(PowerSensorInput<sym>::p_measured)>("p_measured"), rules::is_required,
                             only_state_estimation),
             make_unary_rule(typed_field<decltype(PowerSensorInput<sym>::p_measured)>("p_measured"), rules::is_finite),
             make_unary_rule(typed_field<decltype(PowerSensorInput<sym>::q_measured)>("q_measured"), rules::is_required,
                             only_state_estimation),
             make_unary_rule(typed_field<decltype(PowerSensorInput<sym>::q_measured)>("q_measured"), rules::is_finite),
             make_unary_rule(typed_field<decltype(PowerSensorInput<sym>::p_sigma)>("p_sigma"),
                             rules::is_greater_than_zero),
             make_unary_rule(typed_field<decltype(PowerSensorInput<sym>::q_sigma)>("q_sigma"),
                             rules::is_greater_than_zero),
             make_multi_field_rule(std::tuple{typed_field<decltype(PowerSensorInput<sym>::p_sigma)>("p_sigma"),
                                              typed_field<decltype(PowerSensorInput<sym>::q_sigma)>("q_sigma")},
                                   rules::valid_pq_sigma, only_state_estimation),
             specialized::make_mixed_sensor_rule()},
        .batch_rules = {
            make_update_unary_rule(typed_field<decltype(PowerSensorUpdate<sym>::power_sigma)>("power_sigma"),
                                   rules::is_greater_than_zero),
            make_update_unary_rule(typed_field<decltype(PowerSensorUpdate<sym>::p_measured)>("p_measured"),
                                   rules::is_finite),
            make_update_unary_rule(typed_field<decltype(PowerSensorUpdate<sym>::q_measured)>("q_measured"),
                                   rules::is_finite),
            make_update_unary_rule(typed_field<decltype(PowerSensorUpdate<sym>::p_sigma)>("p_sigma"),
                                   rules::is_greater_than_zero),
            make_update_unary_rule(typed_field<decltype(PowerSensorUpdate<sym>::q_sigma)>("q_sigma"),
                                   rules::is_greater_than_zero),
            make_update_multi_field_rule(std::tuple{typed_field<decltype(PowerSensorInput<sym>::p_sigma)>("p_sigma"),
                                                    typed_field<decltype(PowerSensorInput<sym>::q_sigma)>("q_sigma")},
                                         rules::valid_pq_sigma, only_state_estimation),
            specialized::make_mixed_sensor_rule()}};
}
} // namespace detail

inline ComponentRules const& sym_power_sensor_rule_table() {
    static ComponentRules const component_rules{detail::power_sensor_rule_table<symmetric_t>("sym_power_sensor")};
    return component_rules;
}

inline ComponentRules const& asym_power_sensor_rule_table() {
    static ComponentRules const component_rules{detail::power_sensor_rule_table<asymmetric_t>("asym_power_sensor")};
    return component_rules;
}

} // namespace power_grid_model::validation::components
