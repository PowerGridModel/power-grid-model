// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../fields/input.hpp"
#include "../fields/update.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {

inline ComponentRules const& generic_branch_rule_table() {
    using input = fields<GenericBranchInput>;
    using update = fields<BranchUpdate>;
    using namespace std::string_view_literals;

    static constexpr std::array node_components{"node"sv};
    static ComponentRules const component_rules{
        .component = "generic_branch",
        .input_rules = {make_input_rule(input::from_node, rules::is_required),
                        make_input_rule(input::to_node, rules::is_required),
                        make_valid_id_rule(input::from_node, node_components),
                        make_valid_id_rule(input::to_node, node_components),
                        make_input_rule(input::from_status, rules::is_required),
                        make_input_rule(input::from_status, rules::is_boolean),
                        make_input_rule(input::to_status, rules::is_required),
                        make_input_rule(input::to_status, rules::is_boolean),
                        make_input_rule(input::r1, rules::is_required),
                        make_input_rule(input::r1, rules::is_finite),
                        make_input_rule(input::x1, rules::is_required),
                        make_input_rule(input::x1, rules::is_finite),
                        make_input_rule(input::g1, rules::is_required),
                        make_input_rule(input::g1, rules::is_finite),
                        make_input_rule(input::b1, rules::is_required),
                        make_input_rule(input::b1, rules::is_finite),
                        make_input_rule(input::k, rules::is_finite),
                        make_input_rule(input::k, rules::is_greater_than_zero),
                        make_input_rule(input::theta, rules::is_finite),
                        make_input_rule(input::sn, rules::is_finite),
                        make_input_rule(input::sn, rules::is_greater_than_or_equal_to_zero)},
        .batch_rules = {make_update_rule(update::from_status, rules::is_boolean),
                        make_update_rule(update::to_status, rules::is_boolean)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
