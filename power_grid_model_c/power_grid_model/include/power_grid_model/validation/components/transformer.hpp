// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../../common/enum.hpp"
#include "../fields/input.hpp"
#include "../fields/update.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {

inline ComponentRules const& transformer_rule_table() {
    using input = fields<TransformerInput>;
    using update = fields<TransformerUpdate>;
    using namespace std::string_view_literals;

    static constexpr std::array node_components{"node"sv};
    static ComponentRules const component_rules{
        .component = "transformer",
        .input_rules = {make_input_rule(input::from_node, rules::is_required),
                        make_input_rule(input::to_node, rules::is_required),
                        make_valid_id_rule(input::from_node, node_components),
                        make_valid_id_rule(input::to_node, node_components),
                        make_input_rule(input::from_status, rules::is_required),
                        make_input_rule(input::from_status, rules::is_boolean),
                        make_input_rule(input::to_status, rules::is_required),
                        make_input_rule(input::to_status, rules::is_boolean),
                        make_input_rule(input::u1, rules::is_required),
                        make_input_rule(input::u1, rules::is_finite),
                        make_input_rule(input::u1, rules::is_greater_than_zero),
                        make_input_rule(input::u2, rules::is_required),
                        make_input_rule(input::u2, rules::is_finite),
                        make_input_rule(input::u2, rules::is_greater_than_zero),
                        make_input_rule(input::sn, rules::is_required),
                        make_input_rule(input::sn, rules::is_finite),
                        make_input_rule(input::sn, rules::is_greater_than_zero),
                        make_input_rule(input::uk, rules::is_required),
                        make_input_rule(input::uk, rules::is_finite),
                        make_input_rule(input::uk, rules::is_between_zero_and_one),
                        make_input_rule(input::pk, rules::is_required),
                        make_input_rule(input::pk, rules::is_finite),
                        make_input_rule(input::pk, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::i0, rules::is_required),
                        make_input_rule(input::i0, rules::is_finite),
                        make_input_rule(input::i0, rules::is_less_than_one),
                        make_input_rule(input::p0, rules::is_required),
                        make_input_rule(input::p0, rules::is_finite),
                        make_input_rule(input::p0, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::i0_zero_sequence, rules::is_finite),
                        make_input_rule(input::p0_zero_sequence, rules::is_finite),
                        make_input_rule(input::p0_zero_sequence, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(std::tuple{input::uk, input::pk, input::sn}, rules::is_greater_or_equal_ratio),
                        make_input_rule(std::tuple{input::i0, input::p0, input::sn}, rules::is_greater_or_equal_ratio),
                        make_input_rule(std::tuple{input::i0_zero_sequence, input::p0_zero_sequence, input::sn},
                                        rules::is_greater_or_equal_ratio),
                        make_input_rule(input::winding_from, rules::is_required),
                        make_input_rule(input::winding_from, rules::is_enum<WindingType>),
                        make_input_rule(input::winding_to, rules::is_required),
                        make_input_rule(input::winding_to, rules::is_enum<WindingType>),
                        make_input_rule(input::clock, rules::is_required),
                        make_input_rule(input::clock, rules::is_in_inclusive_range<-12, 12>),
                        make_input_rule(std::tuple{input::clock, input::winding_from, input::winding_to},
                                        rules::valid_transformer_clock),
                        make_input_rule(input::tap_side, rules::is_required),
                        make_input_rule(input::tap_side, rules::is_enum<BranchSide>),
                        make_input_rule(input::tap_min, rules::is_required),
                        make_input_rule(input::tap_max, rules::is_required),
                        make_input_rule(std::tuple{input::tap_pos, input::tap_min, input::tap_max, input::tap_nom},
                                        rules::valid_tap_position),
                        make_input_rule(std::tuple{input::tap_nom, input::tap_min, input::tap_max},
                                        rules::valid_tap_nominal),
                        make_input_rule(input::tap_size, rules::is_required),
                        make_input_rule(input::tap_size, rules::is_finite),
                        make_input_rule(input::tap_size, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::uk_min, rules::is_finite),
                        make_input_rule(input::uk_max, rules::is_finite),
                        make_input_rule(input::uk_min, rules::is_between_zero_and_one),
                        make_input_rule(input::uk_max, rules::is_between_zero_and_one),
                        make_input_rule(std::tuple{input::uk_min, input::pk_min, input::uk, input::pk, input::sn},
                                        rules::effective_is_greater_or_equal_ratio),
                        make_input_rule(std::tuple{input::uk_max, input::pk_max, input::uk, input::pk, input::sn},
                                        rules::effective_is_greater_or_equal_ratio),
                        make_input_rule(input::pk_min, rules::is_finite),
                        make_input_rule(input::pk_min, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::pk_max, rules::is_finite),
                        make_input_rule(input::pk_max, rules::is_greater_than_or_equal_to_zero),
                        make_input_rule(input::r_grounding_from, rules::is_finite),
                        make_input_rule(input::x_grounding_from, rules::is_finite),
                        make_input_rule(input::r_grounding_to, rules::is_finite),
                        make_input_rule(input::x_grounding_to, rules::is_finite)},
        .batch_rules = {make_update_rule(update::from_status, rules::is_boolean),
                        make_update_rule(update::to_status, rules::is_boolean),
                        make_update_rule(std::tuple{update::tap_pos, input::tap_min, input::tap_max, input::tap_nom},
                                         rules::valid_tap_position)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
