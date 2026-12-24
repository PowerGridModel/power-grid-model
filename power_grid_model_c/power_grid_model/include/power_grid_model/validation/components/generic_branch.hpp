// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../../auxiliary/input.hpp"
#include "../../auxiliary/update.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {

inline ComponentRules const& generic_branch_rule_table() {
    using namespace std::string_view_literals;

    static constexpr std::array node_components{"node"sv};
    static ComponentRules const component_rules{
        .component = "generic_branch",
        .input_rules =
            {make_input_rule(typed_field<decltype(GenericBranchInput::from_node)>("from_node"), rules::is_required),
             make_input_rule(typed_field<decltype(GenericBranchInput::to_node)>("to_node"), rules::is_required),
             make_valid_id_rule(typed_field<decltype(GenericBranchInput::from_node)>("from_node"), node_components),
             make_valid_id_rule(typed_field<decltype(GenericBranchInput::to_node)>("to_node"), node_components),
             make_input_rule(typed_field<decltype(GenericBranchInput::from_status)>("from_status"), rules::is_required),
             make_input_rule(typed_field<decltype(GenericBranchInput::from_status)>("from_status"), rules::is_boolean),
             make_input_rule(typed_field<decltype(GenericBranchInput::to_status)>("to_status"), rules::is_required),
             make_input_rule(typed_field<decltype(GenericBranchInput::to_status)>("to_status"), rules::is_boolean),
             make_input_rule(typed_field<decltype(GenericBranchInput::r1)>("r1"), rules::is_required),
             make_input_rule(typed_field<decltype(GenericBranchInput::r1)>("r1"), rules::is_finite),
             make_input_rule(typed_field<decltype(GenericBranchInput::x1)>("x1"), rules::is_required),
             make_input_rule(typed_field<decltype(GenericBranchInput::x1)>("x1"), rules::is_finite),
             make_input_rule(typed_field<decltype(GenericBranchInput::g1)>("g1"), rules::is_required),
             make_input_rule(typed_field<decltype(GenericBranchInput::g1)>("g1"), rules::is_finite),
             make_input_rule(typed_field<decltype(GenericBranchInput::b1)>("b1"), rules::is_required),
             make_input_rule(typed_field<decltype(GenericBranchInput::b1)>("b1"), rules::is_finite),
             make_input_rule(typed_field<decltype(GenericBranchInput::k)>("k"), rules::is_finite),
             make_input_rule(typed_field<decltype(GenericBranchInput::k)>("k"), rules::is_greater_than_zero),
             make_input_rule(typed_field<decltype(GenericBranchInput::theta)>("theta"), rules::is_finite),
             make_input_rule(typed_field<decltype(GenericBranchInput::sn)>("sn"), rules::is_finite),
             make_input_rule(typed_field<decltype(GenericBranchInput::sn)>("sn"),
                             rules::is_greater_than_or_equal_to_zero)},
        .batch_rules = {
            make_update_rule(typed_field<decltype(BranchUpdate::from_status)>("from_status"), rules::is_boolean),
            make_update_rule(typed_field<decltype(BranchUpdate::to_status)>("to_status"), rules::is_boolean)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
