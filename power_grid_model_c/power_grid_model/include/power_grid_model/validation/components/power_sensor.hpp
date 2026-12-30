// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../../common/common.hpp"
#include "../../common/enum.hpp"
#include "../context.hpp"
#include "../fields/input.hpp"
#include "../fields/update.hpp"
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
template <symmetry_tag sym> inline ComponentRules power_sensor_rule_table(std::string_view component) {
    using input = fields<PowerSensorInput<sym>>;
    using update = fields<PowerSensorUpdate<sym>>;
    using namespace std::string_view_literals;
    using ConditionalValidationType::only_state_estimation;
    using enum MeasuredTerminalType;
    using RefComponentsTableEntry = std::pair<MeasuredTerminalType, std::span<std::string_view const>>;

    static constexpr std::array measured_objects{
        "node"sv,   "line"sv,  "asym_line"sv, "generic_branch"sv, "transformer"sv, "three_winding_transformer"sv,
        "source"sv, "shunt"sv, "sym_load"sv,  "asym_load"sv,      "sym_gen"sv,     "asym_gen"sv};
    static constexpr std::array branches{"line"sv, "asym_line"sv, "generic_branch"sv, "transformer"sv};
    static constexpr std::array sources{"source"sv};
    static constexpr std::array shunts{"shunt"sv};
    static constexpr std::array loads{"sym_load"sv, "asym_load"sv};
    static constexpr std::array generators{"sym_gen"sv, "asym_gen"sv};
    static constexpr std::array three_winding_transformers{"three_winding_transformer"sv};
    static constexpr std::array nodes{"node"sv};

    static constexpr std::array terminal_type_to_ref_components{
        RefComponentsTableEntry{branch_from, branches},
        RefComponentsTableEntry{branch_to, branches},
        RefComponentsTableEntry{source, sources},
        RefComponentsTableEntry{shunt, shunts},
        RefComponentsTableEntry{load, loads},
        RefComponentsTableEntry{generator, generators},
        RefComponentsTableEntry{branch3_1, three_winding_transformers},
        RefComponentsTableEntry{branch3_2, three_winding_transformers},
        RefComponentsTableEntry{branch3_3, three_winding_transformers},
        RefComponentsTableEntry{node, nodes},
    };

    return ComponentRules{
        .component = component,
        .input_rules = {make_input_rule(input::measured_object, rules::is_required),
                        make_valid_id_rule(input::measured_object, measured_objects),
                        make_filtered_valid_id_rule(input::measured_object, input::measured_terminal_type,
                                                    terminal_type_to_ref_components),
                        make_input_rule(input::measured_terminal_type, rules::is_required),
                        make_input_rule(input::measured_terminal_type, rules::is_enum<MeasuredTerminalType>),
                        make_input_rule(input::power_sigma, rules::is_greater_than_zero),
                        make_input_rule(input::p_measured, rules::is_required, only_state_estimation),
                        make_input_rule(input::p_measured, rules::is_finite),
                        make_input_rule(input::q_measured, rules::is_required, only_state_estimation),
                        make_input_rule(input::q_measured, rules::is_finite),
                        make_input_rule(input::p_sigma, rules::is_greater_than_zero),
                        make_input_rule(input::q_sigma, rules::is_greater_than_zero),
                        make_input_rule(std::tuple{input::power_sigma, input::p_sigma, input::q_sigma},
                                        rules::valid_power_sigma_alternative, only_state_estimation),
                        make_input_rule(std::tuple{input::p_sigma, input::q_sigma}, rules::valid_pq_sigma,
                                        only_state_estimation),
                        specialized::make_mixed_sensor_rule()},
        .batch_rules = {make_update_rule(update::power_sigma, rules::is_greater_than_zero),
                        make_update_rule(update::p_measured, rules::is_finite),
                        make_update_rule(update::q_measured, rules::is_finite),
                        make_update_rule(update::p_sigma, rules::is_greater_than_zero),
                        make_update_rule(update::q_sigma, rules::is_greater_than_zero),
                        make_update_rule(std::tuple{input::p_sigma, input::q_sigma}, rules::valid_pq_sigma,
                                         only_state_estimation)}};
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
