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

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {

inline ComponentRules const& line_rule_table() {
    using namespace std::string_view_literals;
    using ConditionalValidationType::only_asymmetric;

    static constexpr std::array node_components{"node"sv};
    static ComponentRules const component_rules{
        .component = "line",
        .input_rules =
            {make_input_rule(typed_field<decltype(LineInput::from_node)>("from_node"), rules::is_required),
             make_input_rule(typed_field<decltype(LineInput::to_node)>("to_node"), rules::is_required),
             make_valid_id_rule(typed_field<decltype(LineInput::from_node)>("from_node"), node_components),
             make_valid_id_rule(typed_field<decltype(LineInput::to_node)>("to_node"), node_components),
             make_input_rule(typed_field<decltype(LineInput::from_status)>("from_status"), rules::is_required),
             make_input_rule(typed_field<decltype(LineInput::from_status)>("from_status"), rules::is_boolean),
             make_input_rule(typed_field<decltype(LineInput::to_status)>("to_status"), rules::is_required),
             make_input_rule(typed_field<decltype(LineInput::to_status)>("to_status"), rules::is_boolean),
             make_input_rule(typed_field<decltype(LineInput::r1)>("r1"), rules::is_required),
             make_input_rule(typed_field<decltype(LineInput::r1)>("r1"), rules::is_finite),
             make_input_rule(typed_field<decltype(LineInput::x1)>("x1"), rules::is_required),
             make_input_rule(typed_field<decltype(LineInput::x1)>("x1"), rules::is_finite),
             make_input_rule(typed_field<decltype(LineInput::c1)>("c1"), rules::is_required),
             make_input_rule(typed_field<decltype(LineInput::c1)>("c1"), rules::is_finite),
             make_input_rule(typed_field<decltype(LineInput::tan1)>("tan1"), rules::is_required),
             make_input_rule(typed_field<decltype(LineInput::tan1)>("tan1"), rules::is_finite),
             make_input_rule(typed_field<decltype(LineInput::r0)>("r0"), rules::is_required, only_asymmetric),
             make_input_rule(typed_field<decltype(LineInput::r0)>("r0"), rules::is_finite),
             make_input_rule(typed_field<decltype(LineInput::x0)>("x0"), rules::is_required, only_asymmetric),
             make_input_rule(typed_field<decltype(LineInput::x0)>("x0"), rules::is_finite),
             make_input_rule(typed_field<decltype(LineInput::c0)>("c0"), rules::is_required, only_asymmetric),
             make_input_rule(typed_field<decltype(LineInput::c0)>("c0"), rules::is_finite),
             make_input_rule(typed_field<decltype(LineInput::tan0)>("tan0"), rules::is_required, only_asymmetric),
             make_input_rule(typed_field<decltype(LineInput::tan0)>("tan0"), rules::is_finite),
             make_input_rule(typed_field<decltype(LineInput::i_n)>("i_n"), rules::is_finite),
             make_input_rule(typed_field<decltype(LineInput::i_n)>("i_n"), rules::is_greater_than_zero),
             make_input_rule(
                 std::tuple{typed_field<decltype(LineInput::r1)>("r1"), typed_field<decltype(LineInput::x1)>("x1")},
                 rules::not_both_zero),
             make_input_rule(
                 std::tuple{typed_field<decltype(LineInput::r0)>("r0"), typed_field<decltype(LineInput::x0)>("x0")},
                 rules::not_both_zero)},
        .batch_rules = {
            make_update_rule(typed_field<decltype(BranchUpdate::from_status)>("from_status"), rules::is_boolean),
            make_update_rule(typed_field<decltype(BranchUpdate::to_status)>("to_status"), rules::is_boolean)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
