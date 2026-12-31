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
#include "power_grid_model/auxiliary/input.hpp"
#include "power_grid_model/validation/context.hpp"

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {

inline ComponentRules const& source_rule_table() {
    using input = fields<SourceInput>;
    using update = fields<SourceUpdate>;
    using namespace std::string_view_literals;
    using ConditionalValidationType::only_power_flow;
    using ConditionalValidationType::only_short_circuit;

    static constexpr std::array node_components{"node"sv};
    static ComponentRules const component_rules{
        .component = "source",
        .input_rules = {make_input_rule(input::node, rules::is_required),
                        make_valid_id_rule(input::node, node_components),
                        make_input_rule(input::status, rules::is_required),
                        make_input_rule(input::status, rules::is_boolean),
                        make_input_rule(input::u_ref, rules::is_required, only_power_flow),
                        make_input_rule(input::u_ref, rules::is_finite),
                        make_input_rule(input::u_ref, rules::is_greater_than_zero),
                        make_input_rule(input::u_ref_angle, rules::is_finite),
                        make_input_rule(input::sk, rules::is_finite, only_short_circuit),
                        make_input_rule(input::sk, rules::is_greater_than_zero),
                        make_input_rule(input::sk, rules::is_less_than_or_equal_to<1e50>, only_short_circuit),
                        make_input_rule(input::rx_ratio, rules::is_finite),
                        make_input_rule(input::rx_ratio, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::z01_ratio, rules::is_finite),
                        make_input_rule(input::z01_ratio, rules::is_greater_than_zero)},
        .batch_rules = {make_update_rule(update::status, rules::is_boolean),
                        make_update_rule(update::u_ref, rules::is_finite),
                        make_update_rule(update::u_ref, rules::is_greater_than_zero),
                        make_update_rule(update::u_ref_angle, rules::is_finite),
                        make_update_rule(update::sk, rules::is_finite, only_short_circuit),
                        make_update_rule(update::sk, rules::is_greater_than_zero),
                        make_update_rule(update::sk, rules::is_less_than_or_equal_to<1e50>, only_short_circuit),
                        make_update_rule(update::rx_ratio, rules::is_finite),
                        make_update_rule(update::rx_ratio, rules::is_greater_than_or_equal_to_zero),
                        make_update_rule(update::z01_ratio, rules::is_finite),
                        make_update_rule(update::z01_ratio, rules::is_greater_than_zero)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
