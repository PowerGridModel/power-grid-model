// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../../auxiliary/input.hpp"
#include "../../auxiliary/update.hpp"
#include "../../common/common.hpp"
#include "../context.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {
namespace detail {
template <symmetry_tag sym> inline ComponentRules voltage_sensor_rule_table(std::string_view component) {
    using namespace std::string_view_literals;
    using ConditionalValidationType::only_state_estimation;

    static constexpr std::array nodes{"node"sv};
    return ComponentRules{
        .component = component,
        .input_rules =
            {make_input_rule(typed_field<decltype(VoltageSensorInput<sym>::measured_object)>("measured_object"),
                             rules::is_required),
             make_valid_id_rule(typed_field<decltype(VoltageSensorInput<sym>::measured_object)>("measured_object"),
                                nodes),
             make_input_rule(typed_field<decltype(VoltageSensorInput<sym>::u_sigma)>("u_sigma"), rules::is_required,
                             only_state_estimation),
             make_input_rule(typed_field<decltype(VoltageSensorInput<sym>::u_sigma)>("u_sigma"),
                             rules::is_greater_than_zero),
             make_input_rule(typed_field<decltype(VoltageSensorInput<sym>::u_measured)>("u_measured"),
                             rules::is_required, only_state_estimation),
             make_input_rule(typed_field<decltype(VoltageSensorInput<sym>::u_measured)>("u_measured"),
                             rules::is_finite),
             make_input_rule(typed_field<decltype(VoltageSensorInput<sym>::u_measured)>("u_measured"),
                             rules::is_greater_than_zero),
             make_input_rule(typed_field<decltype(VoltageSensorInput<sym>::u_angle_measured)>("u_angle_measured"),
                             rules::is_finite)},
        .batch_rules = {
            make_update_rule(typed_field<decltype(VoltageSensorUpdate<sym>::u_sigma)>("u_sigma"),
                             rules::is_greater_than_zero),
            make_update_rule(typed_field<decltype(VoltageSensorUpdate<sym>::u_measured)>("u_measured"),
                             rules::is_finite),
            make_update_rule(typed_field<decltype(VoltageSensorUpdate<sym>::u_measured)>("u_measured"),
                             rules::is_greater_than_zero),
            make_update_rule(typed_field<decltype(VoltageSensorUpdate<sym>::u_angle_measured)>("u_angle_measured"),
                             rules::is_finite)}};
}
} // namespace detail

inline ComponentRules const& sym_voltage_sensor_rule_table() {
    static ComponentRules const component_rules{detail::voltage_sensor_rule_table<symmetric_t>("sym_voltage_sensor")};
    return component_rules;
}

inline ComponentRules const& asym_voltage_sensor_rule_table() {
    static ComponentRules const component_rules{detail::voltage_sensor_rule_table<asymmetric_t>("asym_voltage_sensor")};
    return component_rules;
}

} // namespace power_grid_model::validation::components
