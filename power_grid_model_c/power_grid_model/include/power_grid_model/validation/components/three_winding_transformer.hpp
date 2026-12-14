// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../../auxiliary/input.hpp"
#include "../../common/enum.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {

inline ComponentRules const& three_winding_transformer_rule_table() {
    using namespace std::string_view_literals;

    static constexpr std::array node_components{"node"sv};
    static ComponentRules const component_rules{
        .component = "three_winding_transformer",
        .input_rules =
            {make_unary_rule<&ThreeWindingTransformerInput::node_1>("node_1", rules::is_required),
             make_valid_id_rule<&ThreeWindingTransformerInput::node_1>("node_1", node_components),
             make_unary_rule<&ThreeWindingTransformerInput::node_2>("node_2", rules::is_required),
             make_valid_id_rule<&ThreeWindingTransformerInput::node_2>("node_2", node_components),
             make_unary_rule<&ThreeWindingTransformerInput::node_3>("node_3", rules::is_required),
             make_valid_id_rule<&ThreeWindingTransformerInput::node_3>("node_3", node_components),
             make_unary_rule<&ThreeWindingTransformerInput::status_1>("status_1", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::status_1>("status_1", rules::is_boolean),
             make_unary_rule<&ThreeWindingTransformerInput::status_2>("status_2", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::status_2>("status_2", rules::is_boolean),
             make_unary_rule<&ThreeWindingTransformerInput::status_3>("status_3", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::status_3>("status_3", rules::is_boolean),
             make_unary_rule<&ThreeWindingTransformerInput::u1>("u1", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::u1>("u1", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::u1>("u1", rules::is_greater_than_zero),
             make_unary_rule<&ThreeWindingTransformerInput::u2>("u2", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::u2>("u2", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::u2>("u2", rules::is_greater_than_zero),
             make_unary_rule<&ThreeWindingTransformerInput::u3>("u3", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::u3>("u3", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::u3>("u3", rules::is_greater_than_zero),
             make_unary_rule<&ThreeWindingTransformerInput::sn_1>("sn_1", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::sn_1>("sn_1", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::sn_1>("sn_1", rules::is_greater_than_zero),
             make_unary_rule<&ThreeWindingTransformerInput::sn_2>("sn_2", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::sn_2>("sn_2", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::sn_2>("sn_2", rules::is_greater_than_zero),
             make_unary_rule<&ThreeWindingTransformerInput::sn_3>("sn_3", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::sn_3>("sn_3", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::sn_3>("sn_3", rules::is_greater_than_zero),
             make_unary_rule<&ThreeWindingTransformerInput::uk_12>("uk_12", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::uk_12>("uk_12", rules::is_greater_than_zero),
             make_unary_rule<&ThreeWindingTransformerInput::uk_12>("uk_12", rules::is_less_than_one),
             make_unary_rule<&ThreeWindingTransformerInput::uk_13>("uk_13", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::uk_13>("uk_13", rules::is_greater_than_zero),
             make_unary_rule<&ThreeWindingTransformerInput::uk_13>("uk_13", rules::is_less_than_one),
             make_unary_rule<&ThreeWindingTransformerInput::uk_23>("uk_23", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::uk_23>("uk_23", rules::is_greater_than_zero),
             make_unary_rule<&ThreeWindingTransformerInput::uk_23>("uk_23", rules::is_less_than_one),
             make_unary_rule<&ThreeWindingTransformerInput::pk_12>("pk_12", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::pk_12>("pk_12", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::pk_12>("pk_12", rules::is_greater_than_or_equal_to_zero),
             make_unary_rule<&ThreeWindingTransformerInput::pk_13>("pk_13", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::pk_13>("pk_13", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::pk_13>("pk_13", rules::is_greater_than_or_equal_to_zero),
             make_unary_rule<&ThreeWindingTransformerInput::pk_23>("pk_23", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::pk_23>("pk_23", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::pk_23>("pk_23", rules::is_greater_than_or_equal_to_zero),
             make_unary_rule<&ThreeWindingTransformerInput::i0>("i0", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::i0>("i0", rules::is_less_than_one),
             make_unary_rule<&ThreeWindingTransformerInput::p0>("p0", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::p0>("p0", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::p0>("p0", rules::is_greater_than_or_equal_to_zero),
             make_unary_rule<&ThreeWindingTransformerInput::winding_1>("winding_1", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::winding_1>("winding_1", rules::is_enum<WindingType>),
             make_unary_rule<&ThreeWindingTransformerInput::winding_2>("winding_2", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::winding_2>("winding_2", rules::is_enum<WindingType>),
             make_unary_rule<&ThreeWindingTransformerInput::winding_3>("winding_3", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::winding_3>("winding_3", rules::is_enum<WindingType>),
             make_unary_rule<&ThreeWindingTransformerInput::clock_12>("clock_12", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::clock_12>("clock_12",
                                                                      rules::is_in_inclusive_range<-12, 12>),
             make_unary_rule<&ThreeWindingTransformerInput::clock_13>("clock_13", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::clock_13>("clock_13",
                                                                      rules::is_in_inclusive_range<-12, 12>),
             make_unary_rule<&ThreeWindingTransformerInput::tap_side>("tap_side", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::tap_side>("tap_side", rules::is_enum<Branch3Side>),
             make_unary_rule<&ThreeWindingTransformerInput::tap_min>("tap_min", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::tap_max>("tap_max", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::tap_size>("tap_size", rules::is_required),
             make_unary_rule<&ThreeWindingTransformerInput::tap_size>("tap_size", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::tap_size>("tap_size",
                                                                      rules::is_greater_than_or_equal_to_zero),
             make_unary_rule<&ThreeWindingTransformerInput::uk_12_min>("uk_12_min", rules::is_greater_than_zero),
             make_unary_rule<&ThreeWindingTransformerInput::uk_12_min>("uk_12_min", rules::is_less_than_one),
             make_unary_rule<&ThreeWindingTransformerInput::uk_12_max>("uk_12_max", rules::is_greater_than_zero),
             make_unary_rule<&ThreeWindingTransformerInput::uk_12_max>("uk_12_max", rules::is_less_than_one),
             make_unary_rule<&ThreeWindingTransformerInput::pk_12_min>("pk_12_min", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::pk_12_min>("pk_12_min",
                                                                       rules::is_greater_than_or_equal_to_zero),
             make_unary_rule<&ThreeWindingTransformerInput::pk_12_max>("pk_12_max", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::pk_12_max>("pk_12_max",
                                                                       rules::is_greater_than_or_equal_to_zero),
             make_unary_rule<&ThreeWindingTransformerInput::uk_13_min>("uk_13_min", rules::is_greater_than_zero),
             make_unary_rule<&ThreeWindingTransformerInput::uk_13_min>("uk_13_min", rules::is_less_than_one),
             make_unary_rule<&ThreeWindingTransformerInput::uk_13_max>("uk_13_max", rules::is_greater_than_zero),
             make_unary_rule<&ThreeWindingTransformerInput::uk_13_max>("uk_13_max", rules::is_less_than_one),
             make_unary_rule<&ThreeWindingTransformerInput::pk_13_min>("pk_13_min", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::pk_13_min>("pk_13_min",
                                                                       rules::is_greater_than_or_equal_to_zero),
             make_unary_rule<&ThreeWindingTransformerInput::pk_13_max>("pk_13_max", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::pk_13_max>("pk_13_max",
                                                                       rules::is_greater_than_or_equal_to_zero),
             make_unary_rule<&ThreeWindingTransformerInput::uk_23_min>("uk_23_min", rules::is_greater_than_zero),
             make_unary_rule<&ThreeWindingTransformerInput::uk_23_min>("uk_23_min", rules::is_less_than_one),
             make_unary_rule<&ThreeWindingTransformerInput::uk_23_max>("uk_23_max", rules::is_greater_than_zero),
             make_unary_rule<&ThreeWindingTransformerInput::uk_23_max>("uk_23_max", rules::is_less_than_one),
             make_unary_rule<&ThreeWindingTransformerInput::pk_23_min>("pk_23_min", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::pk_23_min>("pk_23_min",
                                                                       rules::is_greater_than_or_equal_to_zero),
             make_unary_rule<&ThreeWindingTransformerInput::pk_23_max>("pk_23_max", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::pk_23_max>("pk_23_max",
                                                                       rules::is_greater_than_or_equal_to_zero),
             make_unary_rule<&ThreeWindingTransformerInput::r_grounding_1>("r_grounding_1", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::x_grounding_1>("x_grounding_1", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::r_grounding_2>("r_grounding_2", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::x_grounding_2>("x_grounding_2", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::r_grounding_3>("r_grounding_3", rules::is_finite),
             make_unary_rule<&ThreeWindingTransformerInput::x_grounding_3>("x_grounding_3", rules::is_finite)},
        .batch_rules = {make_unary_rule<&ThreeWindingTransformerInput::status_1>("status_1", rules::is_required),
                        make_unary_rule<&ThreeWindingTransformerInput::status_1>("status_1", rules::is_boolean),
                        make_unary_rule<&ThreeWindingTransformerInput::status_2>("status_2", rules::is_required),
                        make_unary_rule<&ThreeWindingTransformerInput::status_2>("status_2", rules::is_boolean),
                        make_unary_rule<&ThreeWindingTransformerInput::status_3>("status_3", rules::is_required),
                        make_unary_rule<&ThreeWindingTransformerInput::status_3>("status_3", rules::is_boolean)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
