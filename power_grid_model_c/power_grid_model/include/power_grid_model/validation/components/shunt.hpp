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
#include "power_grid_model/auxiliary/input.hpp"

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {

inline ComponentRules const& shunt_rule_table() {
    using namespace std::string_view_literals;
    using ConditionalValidationType::only_asymmetric;

    static constexpr std::array node_components{"node"sv};
    static ComponentRules const component_rules{
        .component = "shunt",
        .input_rules = {make_input_rule(typed_field<decltype(ShuntInput::node)>("node"), rules::is_required),
                        make_valid_id_rule(typed_field<decltype(ShuntInput::node)>("node"), node_components),
                        make_input_rule(typed_field<decltype(ShuntInput::status)>("status"), rules::is_required),
                        make_input_rule(typed_field<decltype(ShuntInput::status)>("status"), rules::is_boolean),
                        make_input_rule(typed_field<decltype(ShuntInput::g1)>("g1"), rules::is_required),
                        make_input_rule(typed_field<decltype(ShuntInput::g1)>("g1"), rules::is_finite),
                        make_input_rule(typed_field<decltype(ShuntInput::b1)>("b1"), rules::is_required),
                        make_input_rule(typed_field<decltype(ShuntInput::b1)>("b1"), rules::is_finite),
                        make_input_rule(typed_field<decltype(ShuntInput::g0)>("g0"), rules::is_required,
                                        only_asymmetric),
                        make_input_rule(typed_field<decltype(ShuntInput::g0)>("g0"), rules::is_finite),
                        make_input_rule(typed_field<decltype(ShuntInput::b0)>("b0"), rules::is_required,
                                        only_asymmetric),
                        make_input_rule(typed_field<decltype(ShuntInput::b0)>("b0"), rules::is_finite)},
        .batch_rules = {make_update_rule(typed_field<decltype(ApplianceUpdate::status)>("status"), rules::is_boolean),
                        make_update_rule(typed_field<decltype(ShuntUpdate::g1)>("g1"), rules::is_finite),
                        make_update_rule(typed_field<decltype(ShuntUpdate::b1)>("b1"), rules::is_finite),
                        make_update_rule(typed_field<decltype(ShuntUpdate::g0)>("g0"), rules::is_finite),
                        make_update_rule(typed_field<decltype(ShuntUpdate::b0)>("b0"), rules::is_finite)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
