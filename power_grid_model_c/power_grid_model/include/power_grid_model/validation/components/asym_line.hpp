// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../../auxiliary/input.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {

inline ComponentRules const& asym_line_rule_table() {
    using namespace std::string_view_literals;

    static constexpr std::array node_components{"node"sv};
    static ComponentRules const component_rules{
        .component = "asym_line",
        .input_rules = {make_unary_rule<&AsymLineInput::from_node>("from_node", rules::is_required),
                        make_valid_id_rule<&AsymLineInput::from_node>("from_node", node_components),
                        make_unary_rule<&AsymLineInput::to_node>("to_node", rules::is_required),
                        make_valid_id_rule<&AsymLineInput::to_node>("to_node", node_components),
                        make_unary_rule<&AsymLineInput::from_status>("from_status", rules::is_required),
                        make_unary_rule<&AsymLineInput::from_status>("from_status", rules::is_boolean),
                        make_unary_rule<&AsymLineInput::to_status>("to_status", rules::is_required),
                        make_unary_rule<&AsymLineInput::to_status>("to_status", rules::is_boolean),
                        make_unary_rule<&AsymLineInput::r_aa>("r_aa", rules::is_required),
                        make_unary_rule<&AsymLineInput::r_aa>("r_aa", rules::is_finite),
                        make_unary_rule<&AsymLineInput::r_aa>("r_aa", rules::is_greater_than_zero),
                        make_unary_rule<&AsymLineInput::r_ba>("r_ba", rules::is_required),
                        make_unary_rule<&AsymLineInput::r_ba>("r_ba", rules::is_finite),
                        make_unary_rule<&AsymLineInput::r_ba>("r_ba", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&AsymLineInput::r_bb>("r_bb", rules::is_required),
                        make_unary_rule<&AsymLineInput::r_bb>("r_bb", rules::is_finite),
                        make_unary_rule<&AsymLineInput::r_bb>("r_bb", rules::is_greater_than_zero),
                        make_unary_rule<&AsymLineInput::r_ca>("r_ca", rules::is_required),
                        make_unary_rule<&AsymLineInput::r_ca>("r_ca", rules::is_finite),
                        make_unary_rule<&AsymLineInput::r_ca>("r_ca", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&AsymLineInput::r_cb>("r_cb", rules::is_required),
                        make_unary_rule<&AsymLineInput::r_cb>("r_cb", rules::is_finite),
                        make_unary_rule<&AsymLineInput::r_cb>("r_cb", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&AsymLineInput::r_cc>("r_cc", rules::is_required),
                        make_unary_rule<&AsymLineInput::r_cc>("r_cc", rules::is_finite),
                        make_unary_rule<&AsymLineInput::r_cc>("r_cc", rules::is_greater_than_zero),
                        make_unary_rule<&AsymLineInput::r_na>("r_na", rules::is_finite),
                        make_unary_rule<&AsymLineInput::r_na>("r_na", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&AsymLineInput::r_nb>("r_nb", rules::is_finite),
                        make_unary_rule<&AsymLineInput::r_nb>("r_nb", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&AsymLineInput::r_nc>("r_nc", rules::is_finite),
                        make_unary_rule<&AsymLineInput::r_nc>("r_nc", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&AsymLineInput::r_nn>("r_nn", rules::is_finite),
                        make_unary_rule<&AsymLineInput::r_nn>("r_nn", rules::is_greater_than_zero),
                        make_unary_rule<&AsymLineInput::x_aa>("x_aa", rules::is_required),
                        make_unary_rule<&AsymLineInput::x_aa>("x_aa", rules::is_finite),
                        make_unary_rule<&AsymLineInput::x_aa>("x_aa", rules::is_greater_than_zero),
                        make_unary_rule<&AsymLineInput::x_ba>("x_ba", rules::is_required),
                        make_unary_rule<&AsymLineInput::x_ba>("x_ba", rules::is_finite),
                        make_unary_rule<&AsymLineInput::x_ba>("x_ba", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&AsymLineInput::x_bb>("x_bb", rules::is_required),
                        make_unary_rule<&AsymLineInput::x_bb>("x_bb", rules::is_finite),
                        make_unary_rule<&AsymLineInput::x_bb>("x_bb", rules::is_greater_than_zero),
                        make_unary_rule<&AsymLineInput::x_ca>("x_ca", rules::is_required),
                        make_unary_rule<&AsymLineInput::x_ca>("x_ca", rules::is_finite),
                        make_unary_rule<&AsymLineInput::x_ca>("x_ca", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&AsymLineInput::x_cb>("x_cb", rules::is_required),
                        make_unary_rule<&AsymLineInput::x_cb>("x_cb", rules::is_finite),
                        make_unary_rule<&AsymLineInput::x_cb>("x_cb", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&AsymLineInput::x_cc>("x_cc", rules::is_required),
                        make_unary_rule<&AsymLineInput::x_cc>("x_cc", rules::is_finite),
                        make_unary_rule<&AsymLineInput::x_cc>("x_cc", rules::is_greater_than_zero),
                        make_unary_rule<&AsymLineInput::x_na>("x_na", rules::is_finite),
                        make_unary_rule<&AsymLineInput::x_na>("x_na", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&AsymLineInput::x_nb>("x_nb", rules::is_finite),
                        make_unary_rule<&AsymLineInput::x_nb>("x_nb", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&AsymLineInput::x_nc>("x_nc", rules::is_finite),
                        make_unary_rule<&AsymLineInput::x_nc>("x_nc", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&AsymLineInput::x_nn>("x_nn", rules::is_finite),
                        make_unary_rule<&AsymLineInput::x_nn>("x_nn", rules::is_greater_than_zero),
                        make_unary_rule<&AsymLineInput::c_aa>("c_aa", rules::is_finite),
                        make_unary_rule<&AsymLineInput::c_aa>("c_aa", rules::is_greater_than_zero),
                        make_unary_rule<&AsymLineInput::c_ba>("c_ba", rules::is_finite),
                        make_unary_rule<&AsymLineInput::c_ba>("c_ba", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&AsymLineInput::c_bb>("c_bb", rules::is_finite),
                        make_unary_rule<&AsymLineInput::c_bb>("c_bb", rules::is_greater_than_zero),
                        make_unary_rule<&AsymLineInput::c_ca>("c_ca", rules::is_finite),
                        make_unary_rule<&AsymLineInput::c_ca>("c_ca", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&AsymLineInput::c_cb>("c_cb", rules::is_finite),
                        make_unary_rule<&AsymLineInput::c_cb>("c_cb", rules::is_greater_than_or_equal_to_zero),
                        make_unary_rule<&AsymLineInput::c_cc>("c_cc", rules::is_finite),
                        make_unary_rule<&AsymLineInput::c_cc>("c_cc", rules::is_greater_than_zero),
                        make_unary_rule<&AsymLineInput::c0>("c0", rules::is_finite),
                        make_unary_rule<&AsymLineInput::c0>("c0", rules::is_greater_than_zero),
                        make_unary_rule<&AsymLineInput::c1>("c1", rules::is_finite),
                        make_unary_rule<&AsymLineInput::c1>("c1", rules::is_greater_than_zero),
                        make_unary_rule<&AsymLineInput::i_n>("i_n", rules::is_finite),
                        make_unary_rule<&AsymLineInput::i_n>("i_n", rules::is_greater_than_zero)},
        .batch_rules = {make_unary_rule<&AsymLineInput::from_status>("from_status", rules::is_required),
                        make_unary_rule<&AsymLineInput::from_status>("from_status", rules::is_boolean),
                        make_unary_rule<&AsymLineInput::to_status>("to_status", rules::is_required),
                        make_unary_rule<&AsymLineInput::to_status>("to_status", rules::is_boolean)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
