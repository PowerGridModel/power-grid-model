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

#include <array>
#include <span>
#include <string_view>
#include <utility>

namespace power_grid_model::validation::components {
namespace detail {
template <symmetry_tag sym> inline ComponentRules current_sensor_rule_table(std::string_view component) {
    using namespace std::string_view_literals;
    using ConditionalValidationType::only_state_estimation;
    using enum MeasuredTerminalType;
    using RefComponentsTableEntry = std::pair<MeasuredTerminalType, std::span<std::string_view const>>;

    static constexpr std::array measured_objects{"line"sv, "asym_line"sv, "generic_branch"sv, "transformer"sv,
                                                 "three_winding_transformer"sv};
    static constexpr std::array branches{"line"sv, "asym_line"sv, "generic_branch"sv, "transformer"sv};
    static constexpr std::array three_winding_transformers{"three_winding_transformer"sv};
    static constexpr std::array terminal_type_to_ref_components{
        RefComponentsTableEntry{branch_from, branches},
        RefComponentsTableEntry{branch_to, branches},
        RefComponentsTableEntry{branch3_1, three_winding_transformers},
        RefComponentsTableEntry{branch3_2, three_winding_transformers},
        RefComponentsTableEntry{branch3_3, three_winding_transformers},
    };

    return ComponentRules{
        .component = component,
        .input_rules =
            {make_input_rule(typed_field<decltype(CurrentSensorInput<sym>::measured_object)>("measured_object"),
                             rules::is_required),
             make_valid_id_rule(typed_field<decltype(CurrentSensorInput<sym>::measured_object)>("measured_object"),
                                measured_objects),
             make_filtered_valid_id_rule(
                 typed_field<decltype(CurrentSensorInput<sym>::measured_object)>("measured_object"),
                 typed_field<decltype(CurrentSensorInput<sym>::measured_terminal_type)>("measured_terminal_type"),
                 terminal_type_to_ref_components),
             make_input_rule(
                 typed_field<decltype(CurrentSensorInput<sym>::measured_terminal_type)>("measured_terminal_type"),
                 rules::is_required),
             make_input_rule(
                 typed_field<decltype(CurrentSensorInput<sym>::measured_terminal_type)>("measured_terminal_type"),
                 rules::is_enum<MeasuredTerminalType>),
             make_input_rule(
                 typed_field<decltype(CurrentSensorInput<sym>::measured_terminal_type)>("measured_terminal_type"),
                 rules::supported_current_sensor_terminal),
             make_input_rule(
                 typed_field<decltype(CurrentSensorInput<sym>::angle_measurement_type)>("angle_measurement_type"),
                 rules::is_required),
             make_input_rule(
                 typed_field<decltype(CurrentSensorInput<sym>::angle_measurement_type)>("angle_measurement_type"),
                 rules::is_enum<AngleMeasurementType>),
             make_input_rule(typed_field<decltype(CurrentSensorInput<sym>::i_sigma)>("i_sigma"), rules::is_required,
                             only_state_estimation),
             make_input_rule(typed_field<decltype(CurrentSensorInput<sym>::i_sigma)>("i_sigma"),
                             rules::is_greater_than_zero),
             make_input_rule(typed_field<decltype(CurrentSensorInput<sym>::i_angle_sigma)>("i_angle_sigma"),
                             rules::is_required, only_state_estimation),
             make_input_rule(typed_field<decltype(CurrentSensorInput<sym>::i_angle_sigma)>("i_angle_sigma"),
                             rules::is_greater_than_zero),
             make_input_rule(typed_field<decltype(CurrentSensorInput<sym>::i_measured)>("i_measured"),
                             rules::is_required, only_state_estimation),
             make_input_rule(typed_field<decltype(CurrentSensorInput<sym>::i_measured)>("i_measured"),
                             rules::is_finite),
             make_input_rule(typed_field<decltype(CurrentSensorInput<sym>::i_angle_measured)>("i_angle_measured"),
                             rules::is_required, only_state_estimation),
             make_input_rule(typed_field<decltype(CurrentSensorInput<sym>::i_angle_measured)>("i_angle_measured"),
                             rules::is_finite),
             specialized::make_current_angle_measurement_rule(), specialized::make_global_current_voltage_angle_rule()},
        .batch_rules = {
            make_update_rule(typed_field<decltype(CurrentSensorUpdate<sym>::i_sigma)>("i_sigma"),
                             rules::is_greater_than_zero),
            make_update_rule(typed_field<decltype(CurrentSensorUpdate<sym>::i_angle_sigma)>("i_angle_sigma"),
                             rules::is_greater_than_zero),
            make_update_rule(typed_field<decltype(CurrentSensorUpdate<sym>::i_measured)>("i_measured"),
                             rules::is_finite),
            make_update_rule(typed_field<decltype(CurrentSensorUpdate<sym>::i_angle_measured)>("i_angle_measured"),
                             rules::is_finite),
            specialized::make_global_current_voltage_angle_rule()}};
}
} // namespace detail

inline ComponentRules const& sym_current_sensor_rule_table() {
    static ComponentRules const component_rules{detail::current_sensor_rule_table<symmetric_t>("sym_current_sensor")};
    return component_rules;
}

inline ComponentRules const& asym_current_sensor_rule_table() {
    static ComponentRules const component_rules{detail::current_sensor_rule_table<asymmetric_t>("asym_current_sensor")};
    return component_rules;
}

} // namespace power_grid_model::validation::components
