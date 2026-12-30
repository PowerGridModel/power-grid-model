// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../fields/input.hpp"
#include "../fields/update.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"

namespace power_grid_model::validation::components {

inline ComponentRules const& node_rule_table() {
    using input = fields<NodeInput>;
    static ComponentRules const component_rules{
        .component = "node",
        .input_rules = {make_input_rule(input::u_rated, rules::is_required),
                        make_input_rule(input::u_rated, rules::is_finite),
                        make_input_rule(input::u_rated, rules::is_greater_than_zero)},
        .batch_rules = {}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
