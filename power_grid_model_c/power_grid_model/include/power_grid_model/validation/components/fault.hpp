// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../../auxiliary/input.hpp"
#include "../../common/enum.hpp"
#include "../context.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"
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
        .input_rules = {make_unary_rule<&FaultInput::status>("status", rules::is_required, only_short_circuit),
                        make_unary_rule<&FaultInput::status>("status", rules::is_boolean),
                        make_unary_rule<&FaultInput::fault_type>("fault_type", rules::is_required, only_short_circuit),
                        make_unary_rule<&FaultInput::fault_type>("fault_type", rules::is_enum<FaultType>),
                        make_unary_rule<&FaultInput::fault_phase>("fault_phase", rules::is_enum<FaultPhase>),
                        make_unary_rule<&FaultInput::fault_object>("fault_object", rules::is_required,
                                                                   only_short_circuit),
                        make_valid_id_rule<&FaultInput::fault_object>("fault_object", node_components),
                        make_unary_rule<&FaultInput::r_f>("r_f", rules::is_finite),
                        make_unary_rule<&FaultInput::r_f>("r_f", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&FaultInput::x_f>("x_f", rules::is_finite)},
        .batch_rules = {
            make_unary_rule<&FaultInput::status>("status", rules::is_required, only_short_circuit),
            make_unary_rule<&FaultInput::status>("status", rules::is_boolean),
            make_unary_rule<&FaultInput::fault_type>("fault_type", rules::is_required, only_short_circuit),
            make_unary_rule<&FaultInput::fault_type>("fault_type", rules::is_enum<FaultType>),
            make_unary_rule<&FaultInput::fault_phase>("fault_phase", rules::is_enum<FaultPhase>),
            make_unary_rule<&FaultInput::fault_object>("fault_object", rules::is_required, only_short_circuit),
            make_unary_rule<&FaultInput::r_f>("r_f", rules::is_finite),
            make_unary_rule<&FaultInput::r_f>("r_f", rules::is_greater_than_or_equal_to_zero),
            make_unary_rule<&FaultInput::x_f>("x_f", rules::is_finite)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
