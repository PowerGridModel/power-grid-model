// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../context.hpp"
#include "../fields/input.hpp"
#include "../fields/update.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {

inline ComponentRules const& line_rule_table() {
    using input = fields<LineInput>;
    using update = fields<BranchUpdate>;
    using namespace std::string_view_literals;
    using ConditionalValidationType::only_asymmetric;

    static constexpr std::array node_components{"node"sv};
    static ComponentRules const component_rules{
        .component = "line",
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
                        make_input_rule(input::c1, rules::is_required),
                        make_input_rule(input::c1, rules::is_finite),
                        make_input_rule(input::tan1, rules::is_required),
                        make_input_rule(input::tan1, rules::is_finite),
                        make_input_rule(input::r0, rules::is_required, only_asymmetric),
                        make_input_rule(input::r0, rules::is_finite),
                        make_input_rule(input::x0, rules::is_required, only_asymmetric),
                        make_input_rule(input::x0, rules::is_finite),
                        make_input_rule(input::c0, rules::is_required, only_asymmetric),
                        make_input_rule(input::c0, rules::is_finite),
                        make_input_rule(input::tan0, rules::is_required, only_asymmetric),
                        make_input_rule(input::tan0, rules::is_finite),
                        make_input_rule(input::i_n, rules::is_finite),
                        make_input_rule(input::i_n, rules::is_greater_than_zero),
                        make_input_rule(std::tuple{input::r1, input::x1}, rules::not_both_zero),
                        make_input_rule(std::tuple{input::r0, input::x0}, rules::not_both_zero)},
        .batch_rules = {make_update_rule(update::from_status, rules::is_boolean),
                        make_update_rule(update::to_status, rules::is_boolean)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
