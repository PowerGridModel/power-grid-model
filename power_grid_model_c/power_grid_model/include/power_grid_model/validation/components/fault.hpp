// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../../auxiliary/input.hpp"
#include "../../auxiliary/update.hpp"
#include "../../common/enum.hpp"
#include "../context.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"
#include "../specialized_rules.hpp"
#include "power_grid_model/validation/context.hpp"

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {

inline ComponentRules const& fault_rule_table() {
    using namespace std::string_view_literals;
    using ConditionalValidationType::only_short_circuit;

    static constexpr std::array node_components{"node"sv};
    static ComponentRules const component_rules{
        .component = "fault",
        .input_rules =
            {make_input_rule(typed_field<decltype(FaultInput::status)>("status"), rules::is_required,
                             only_short_circuit),
             make_input_rule(typed_field<decltype(FaultInput::status)>("status"), rules::is_boolean),
             make_input_rule(typed_field<decltype(FaultInput::fault_type)>("fault_type"), rules::is_required,
                             only_short_circuit),
             make_input_rule(typed_field<decltype(FaultInput::fault_type)>("fault_type"), rules::is_enum<FaultType>),
             make_input_rule(typed_field<decltype(FaultInput::fault_phase)>("fault_phase"), rules::is_enum<FaultPhase>),
             make_input_rule(typed_field<decltype(FaultInput::fault_object)>("fault_object"), rules::is_required,
                             only_short_circuit),
             make_valid_id_rule(typed_field<decltype(FaultInput::fault_object)>("fault_object"), node_components),
             make_input_rule(typed_field<decltype(FaultInput::r_f)>("r_f"), rules::is_finite),
             make_input_rule(typed_field<decltype(FaultInput::r_f)>("r_f"), rules::is_greater_than_or_equal_to_zero),
             make_input_rule(typed_field<decltype(FaultInput::x_f)>("x_f"), rules::is_finite),
             make_input_rule(std::tuple{typed_field<decltype(FaultInput::fault_type)>("fault_type"),
                                        typed_field<decltype(FaultInput::fault_phase)>("fault_phase")},
                             rules::valid_fault_phase, only_short_circuit),
             specialized::make_all_enabled_identical_rule(typed_field<decltype(FaultInput::fault_type)>("fault_type"),
                                                          typed_field<decltype(FaultInput::status)>("status"),
                                                          only_short_circuit),
             specialized::make_all_enabled_identical_rule(typed_field<decltype(FaultInput::fault_phase)>("fault_phase"),
                                                          typed_field<decltype(FaultInput::status)>("status"),
                                                          only_short_circuit)},
        .batch_rules = {
            make_update_rule(typed_field<decltype(FaultUpdate::status)>("status"), rules::is_boolean),
            make_update_rule(typed_field<decltype(FaultUpdate::fault_type)>("fault_type"), rules::is_enum<FaultType>),
            make_update_rule(typed_field<decltype(FaultUpdate::fault_phase)>("fault_phase"),
                             rules::is_enum<FaultPhase>),
            make_update_rule(typed_field<decltype(FaultUpdate::r_f)>("r_f"), rules::is_finite),
            make_update_rule(typed_field<decltype(FaultUpdate::r_f)>("r_f"), rules::is_greater_than_or_equal_to_zero),
            make_update_rule(typed_field<decltype(FaultUpdate::x_f)>("x_f"), rules::is_finite),
            specialized::make_all_enabled_identical_rule(typed_field<decltype(FaultInput::fault_type)>("fault_type"),
                                                         typed_field<decltype(FaultInput::status)>("status"),
                                                         only_short_circuit),
            specialized::make_all_enabled_identical_rule(typed_field<decltype(FaultInput::fault_phase)>("fault_phase"),
                                                         typed_field<decltype(FaultInput::status)>("status"),
                                                         only_short_circuit),
            make_update_rule(std::tuple{typed_field<decltype(FaultInput::fault_type)>("fault_type"),
                                        typed_field<decltype(FaultInput::fault_phase)>("fault_phase")},
                             rules::valid_fault_phase, only_short_circuit)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
