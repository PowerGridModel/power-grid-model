// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../../auxiliary/input.hpp"
#include "../../common/common.hpp"
#include "../../common/enum.hpp"
#include "../context.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"

#include <array>
#include <span>
#include <string_view>
#include <utility>

namespace power_grid_model::validation::components {
namespace detail {
template <symmetry_tag sym> inline ComponentRules power_sensor_rule_table(std::string_view component) {
    using ConditionalValidationType::only_state_estimation;
    using enum MeasuredTerminalType;

    static constexpr std::array<std::string_view, 12> measured_objects{
        "node",   "line",  "asym_line", "generic_branch", "transformer", "three_winding_transformer",
        "source", "shunt", "sym_load",  "asym_load",      "sym_gen",     "asym_gen"};
    static constexpr std::array<std::string_view, 4> branches{"line", "asym_line", "generic_branch", "transformer"};
    static constexpr std::array<std::string_view, 1> sources{"source"};
    static constexpr std::array<std::string_view, 1> shunts{"shunt"};
    static constexpr std::array<std::string_view, 2> loads{"sym_load", "asym_load"};
    static constexpr std::array<std::string_view, 2> generators{"sym_gen", "asym_gen"};
    static constexpr std::array<std::string_view, 1> three_winding_transformers{"three_winding_transformer"};
    static constexpr std::array<std::string_view, 1> nodes{"node"};

    static constexpr std::array<std::pair<MeasuredTerminalType, std::span<std::string_view const>>, 10>
        terminal_type_to_ref_components{{
            {branch_from, branches},
            {branch_to, branches},
            {source, sources},
            {shunt, shunts},
            {load, loads},
            {generator, generators},
            {branch3_1, three_winding_transformers},
            {branch3_2, three_winding_transformers},
            {branch3_3, three_winding_transformers},
            {node, nodes},
        }};

    return ComponentRules{
        .component = component,
        .input_rules = {make_unary_rule<&PowerSensorInput<sym>::measured_object>("measured_object", rules::is_required),
                        make_unary_rule<&PowerSensorInput<sym>::measured_terminal_type>("measured_terminal_type",
                                                                                        rules::is_required),
                        make_unary_rule<&PowerSensorInput<sym>::measured_terminal_type>(
                            "measured_terminal_type", rules::is_enum<MeasuredTerminalType>),
                        make_valid_id_rule<&SymPowerSensorInput::measured_object>("measured_object", measured_objects),
                        make_filtered_valid_id_rule<&SymPowerSensorInput::measured_object,
                                                    &SymPowerSensorInput::measured_terminal_type>(
                            "measured_object", "measured_terminal_type", terminal_type_to_ref_components),
                        make_unary_rule<&PowerSensorInput<sym>::power_sigma>("power_sigma",
                                                                             rules::is_greater_than_zero),
                        make_unary_rule<&PowerSensorInput<sym>::p_measured>("p_measured", rules::is_required,
                                                                            only_state_estimation),
                        make_unary_rule<&PowerSensorInput<sym>::p_measured>("p_measured", rules::is_finite),
                        make_unary_rule<&PowerSensorInput<sym>::q_measured>("q_measured", rules::is_required,
                                                                            only_state_estimation),
                        make_unary_rule<&PowerSensorInput<sym>::q_measured>("q_measured", rules::is_finite),
                        make_unary_rule<&PowerSensorInput<sym>::p_sigma>("p_sigma", rules::is_greater_than_zero),
                        make_unary_rule<&PowerSensorInput<sym>::q_sigma>("q_sigma", rules::is_greater_than_zero)},
        .batch_rules = {
            make_unary_rule<&PowerSensorInput<sym>::power_sigma>("power_sigma", rules::is_greater_than_zero),
            make_unary_rule<&PowerSensorInput<sym>::p_measured>("p_measured", rules::is_required,
                                                                only_state_estimation),
            make_unary_rule<&PowerSensorInput<sym>::p_measured>("p_measured", rules::is_finite),
            make_unary_rule<&PowerSensorInput<sym>::q_measured>("q_measured", rules::is_required,
                                                                only_state_estimation),
            make_unary_rule<&PowerSensorInput<sym>::q_measured>("q_measured", rules::is_finite),
            make_unary_rule<&PowerSensorInput<sym>::p_sigma>("p_sigma", rules::is_greater_than_zero),
            make_unary_rule<&PowerSensorInput<sym>::q_sigma>("q_sigma", rules::is_greater_than_zero)}};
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
