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

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {

inline ComponentRules const& shunt_rule_table() {
    using input = fields<ShuntInput>;
    using update = fields<ShuntUpdate>;
    using base_update = fields<ApplianceUpdate>;
    using namespace std::string_view_literals;
    using ConditionalValidationType::only_asymmetric;

    static constexpr std::array node_components{"node"sv};
    static ComponentRules const component_rules{
        .component = "shunt",
        .input_rules = {make_input_rule(input::node, rules::is_required),
                        make_valid_id_rule(input::node, node_components),
                        make_input_rule(input::status, rules::is_required),
                        make_input_rule(input::status, rules::is_boolean),
                        make_input_rule(input::g1, rules::is_required), make_input_rule(input::g1, rules::is_finite),
                        make_input_rule(input::b1, rules::is_required), make_input_rule(input::b1, rules::is_finite),
                        make_input_rule(input::g0, rules::is_required, only_asymmetric),
                        make_input_rule(input::g0, rules::is_finite),
                        make_input_rule(input::b0, rules::is_required, only_asymmetric),
                        make_input_rule(input::b0, rules::is_finite)},
        .batch_rules = {make_update_rule(base_update::status, rules::is_boolean),
                        make_update_rule(update::g1, rules::is_finite), make_update_rule(update::b1, rules::is_finite),
                        make_update_rule(update::g0, rules::is_finite),
                        make_update_rule(update::b0, rules::is_finite)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
