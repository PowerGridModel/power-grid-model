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

inline ComponentRules const& asym_line_rule_table() {
    using input = fields<AsymLineInput>;
    using update = fields<BranchUpdate>;
    using namespace std::string_view_literals;

    static constexpr std::array node_components{"node"sv};
    static ComponentRules const component_rules{
        .component = "asym_line",
        .input_rules = {make_input_rule(input::from_node, rules::is_required),
                        make_input_rule(input::to_node, rules::is_required),
                        make_valid_id_rule(input::from_node, node_components),
                        make_valid_id_rule(input::to_node, node_components),
                        make_input_rule(input::from_status, rules::is_required),
                        make_input_rule(input::from_status, rules::is_boolean),
                        make_input_rule(input::to_status, rules::is_required),
                        make_input_rule(input::to_status, rules::is_boolean),
                        make_input_rule(input::r_aa, rules::is_required),
                        make_input_rule(input::r_aa, rules::is_finite),
                        make_input_rule(input::r_aa, rules::is_greater_than_zero),
                        make_input_rule(input::r_ba, rules::is_required),
                        make_input_rule(input::r_ba, rules::is_finite),
                        make_input_rule(input::r_ba, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::r_bb, rules::is_required),
                        make_input_rule(input::r_bb, rules::is_finite),
                        make_input_rule(input::r_bb, rules::is_greater_than_zero),
                        make_input_rule(input::r_ca, rules::is_required),
                        make_input_rule(input::r_ca, rules::is_finite),
                        make_input_rule(input::r_ca, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::r_cb, rules::is_required),
                        make_input_rule(input::r_cb, rules::is_finite),
                        make_input_rule(input::r_cb, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::r_cc, rules::is_required),
                        make_input_rule(input::r_cc, rules::is_finite),
                        make_input_rule(input::r_cc, rules::is_greater_than_zero),
                        make_input_rule(input::r_na, rules::is_finite),
                        make_input_rule(input::r_na, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::r_nb, rules::is_finite),
                        make_input_rule(input::r_nb, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::r_nc, rules::is_finite),
                        make_input_rule(input::r_nc, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::r_nn, rules::is_finite),
                        make_input_rule(input::r_nn, rules::is_greater_than_zero),
                        make_input_rule(input::x_aa, rules::is_required),
                        make_input_rule(input::x_aa, rules::is_finite),
                        make_input_rule(input::x_aa, rules::is_greater_than_zero),
                        make_input_rule(input::x_ba, rules::is_required),
                        make_input_rule(input::x_ba, rules::is_finite),
                        make_input_rule(input::x_ba, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::x_bb, rules::is_required),
                        make_input_rule(input::x_bb, rules::is_finite),
                        make_input_rule(input::x_bb, rules::is_greater_than_zero),
                        make_input_rule(input::x_ca, rules::is_required),
                        make_input_rule(input::x_ca, rules::is_finite),
                        make_input_rule(input::x_ca, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::x_cb, rules::is_required),
                        make_input_rule(input::x_cb, rules::is_finite),
                        make_input_rule(input::x_cb, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::x_cc, rules::is_required),
                        make_input_rule(input::x_cc, rules::is_finite),
                        make_input_rule(input::x_cc, rules::is_greater_than_zero),
                        make_input_rule(input::x_na, rules::is_finite),
                        make_input_rule(input::x_na, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::x_nb, rules::is_finite),
                        make_input_rule(input::x_nb, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::x_nc, rules::is_finite),
                        make_input_rule(input::x_nc, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::x_nn, rules::is_finite),
                        make_input_rule(input::x_nn, rules::is_greater_than_zero),
                        make_input_rule(input::c_aa, rules::is_finite),
                        make_input_rule(input::c_aa, rules::is_greater_than_zero),
                        make_input_rule(input::c_ba, rules::is_finite),
                        make_input_rule(input::c_ba, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::c_bb, rules::is_finite),
                        make_input_rule(input::c_bb, rules::is_greater_than_zero),
                        make_input_rule(input::c_ca, rules::is_finite),
                        make_input_rule(input::c_ca, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::c_cb, rules::is_finite),
                        make_input_rule(input::c_cb, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::c_cc, rules::is_finite),
                        make_input_rule(input::c_cc, rules::is_greater_than_zero),
                        make_input_rule(input::c0, rules::is_finite),
                        make_input_rule(input::c0, rules::is_greater_than_zero),
                        make_input_rule(input::c1, rules::is_finite),
                        make_input_rule(input::c1, rules::is_greater_than_zero),
                        make_input_rule(input::i_n, rules::is_finite),
                        make_input_rule(input::i_n, rules::is_greater_than_zero),
                        make_input_rule(std::tuple{input::r_na, input::r_nb, input::r_nc, input::r_nn, input::x_na,
                                                   input::x_nb, input::x_nc, input::x_nn},
                                        rules::no_strict_subset_missing),
                        make_input_rule(std::tuple{input::c_aa, input::c_ba, input::c_bb, input::c_ca, input::c_cb,
                                                   input::c_cc},
                                        rules::no_strict_subset_missing),
                        make_input_rule(std::tuple{input::c0, input::c1}, rules::no_strict_subset_missing),
                        make_input_rule(std::tuple{input::c_aa, input::c_ba, input::c_bb, input::c_ca, input::c_cb,
                                                   input::c_cc, input::c0, input::c1},
                                        rules::not_all_missing)},
        .batch_rules = {make_update_rule(update::from_status, rules::is_boolean),
                        make_update_rule(update::to_status, rules::is_boolean)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
