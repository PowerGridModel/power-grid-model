// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../../auxiliary/input.hpp"
#include "../context.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {

inline ComponentRules const& voltage_regulator_rule_table() {
    using namespace std::string_view_literals;
    using ConditionalValidationType::only_power_flow;

    static constexpr std::array regulated_objects{"sym_gen"sv, "asym_gen"sv, "sym_load"sv, "asym_load"sv};
    static ComponentRules const component_rules{
        .component = "voltage_regulator",
        .input_rules = {make_unary_rule<&VoltageRegulatorInput::regulated_object>("regulated_object",
                                                                                  rules::is_required),
                        make_valid_id_rule<&VoltageRegulatorInput::regulated_object>("regulated_object",
                                                                                     regulated_objects),
                        make_unary_rule<&VoltageRegulatorInput::status>("status", rules::is_required),
                        make_unary_rule<&VoltageRegulatorInput::status>("status", rules::is_boolean),
                        make_unary_rule<&VoltageRegulatorInput::u_ref>("u_ref", rules::is_required, only_power_flow),
                        make_unary_rule<&VoltageRegulatorInput::u_ref>("u_ref", rules::is_finite),
                        make_unary_rule<&VoltageRegulatorInput::u_ref>("u_ref", rules::is_greater_than_zero),
                        make_unary_rule<&VoltageRegulatorInput::q_min>("q_min", rules::is_finite),
                        make_unary_rule<&VoltageRegulatorInput::q_max>("q_max", rules::is_finite)},
        .batch_rules = {make_unary_rule<&VoltageRegulatorInput::status>("status", rules::is_required),
                        make_unary_rule<&VoltageRegulatorInput::status>("status", rules::is_boolean),
                        make_unary_rule<&VoltageRegulatorInput::u_ref>("u_ref", rules::is_required, only_power_flow),
                        make_unary_rule<&VoltageRegulatorInput::u_ref>("u_ref", rules::is_finite),
                        make_unary_rule<&VoltageRegulatorInput::u_ref>("u_ref", rules::is_greater_than_zero),
                        make_unary_rule<&VoltageRegulatorInput::q_min>("q_min", rules::is_finite),
                        make_unary_rule<&VoltageRegulatorInput::q_max>("q_max", rules::is_finite)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
