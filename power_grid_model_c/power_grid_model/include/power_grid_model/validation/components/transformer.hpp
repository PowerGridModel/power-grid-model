// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../../auxiliary/input.hpp"
#include "../../auxiliary/update.hpp"
#include "../../common/enum.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"

#include <array>
#include <string_view>

namespace power_grid_model::validation::components {

inline ComponentRules const& transformer_rule_table() {
    using namespace std::string_view_literals;

    static constexpr std::array node_components{"node"sv};
    static ComponentRules const component_rules{
        .component = "transformer",
        .input_rules =
            {make_input_rule(typed_field<decltype(TransformerInput::from_node)>("from_node"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::to_node)>("to_node"), rules::is_required),
             make_valid_id_rule(typed_field<decltype(TransformerInput::from_node)>("from_node"), node_components),
             make_valid_id_rule(typed_field<decltype(TransformerInput::to_node)>("to_node"), node_components),
             make_input_rule(typed_field<decltype(TransformerInput::from_status)>("from_status"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::from_status)>("from_status"), rules::is_boolean),
             make_input_rule(typed_field<decltype(TransformerInput::to_status)>("to_status"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::to_status)>("to_status"), rules::is_boolean),
             make_input_rule(typed_field<decltype(TransformerInput::u1)>("u1"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::u1)>("u1"), rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerInput::u1)>("u1"), rules::is_greater_than_zero),
             make_input_rule(typed_field<decltype(TransformerInput::u2)>("u2"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::u2)>("u2"), rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerInput::u2)>("u2"), rules::is_greater_than_zero),
             make_input_rule(typed_field<decltype(TransformerInput::sn)>("sn"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::sn)>("sn"), rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerInput::sn)>("sn"), rules::is_greater_than_zero),
             make_input_rule(typed_field<decltype(TransformerInput::uk)>("uk"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::uk)>("uk"), rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerInput::uk)>("uk"), rules::is_between_zero_and_one),
             make_input_rule(typed_field<decltype(TransformerInput::pk)>("pk"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::pk)>("pk"), rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerInput::pk)>("pk"),
                             rules::is_greater_than_or_equal_to_zero),
             make_input_rule(typed_field<decltype(TransformerInput::i0)>("i0"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::i0)>("i0"), rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerInput::i0)>("i0"), rules::is_less_than_one),
             make_input_rule(typed_field<decltype(TransformerInput::p0)>("p0"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::p0)>("p0"), rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerInput::p0)>("p0"),
                             rules::is_greater_than_or_equal_to_zero),
             make_input_rule(std::tuple{typed_field<decltype(TransformerInput::uk)>("uk"),
                                        typed_field<decltype(TransformerInput::pk)>("pk"),
                                        typed_field<decltype(TransformerInput::sn)>("sn")},
                             rules::is_greater_or_equal_ratio),
             make_input_rule(std::tuple{typed_field<decltype(TransformerInput::i0)>("i0"),
                                        typed_field<decltype(TransformerInput::p0)>("p0"),
                                        typed_field<decltype(TransformerInput::sn)>("sn")},
                             rules::is_greater_or_equal_ratio),
             make_input_rule(typed_field<decltype(TransformerInput::winding_from)>("winding_from"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::winding_from)>("winding_from"),
                             rules::is_enum<WindingType>),
             make_input_rule(typed_field<decltype(TransformerInput::winding_to)>("winding_to"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::winding_to)>("winding_to"),
                             rules::is_enum<WindingType>),
             make_input_rule(typed_field<decltype(TransformerInput::clock)>("clock"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::clock)>("clock"),
                             rules::is_in_inclusive_range<-12, 12>),
             make_input_rule(std::tuple{typed_field<decltype(TransformerInput::clock)>("clock"),
                                        typed_field<decltype(TransformerInput::winding_from)>("winding_from"),
                                        typed_field<decltype(TransformerInput::winding_to)>("winding_to")},
                             rules::valid_transformer_clock),
             make_input_rule(typed_field<decltype(TransformerInput::tap_side)>("tap_side"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::tap_side)>("tap_side"), rules::is_enum<BranchSide>),
             make_input_rule(typed_field<decltype(TransformerInput::tap_min)>("tap_min"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::tap_max)>("tap_max"), rules::is_required),
             make_input_rule(std::tuple{typed_field<decltype(TransformerInput::tap_pos)>("tap_pos"),
                                        typed_field<decltype(TransformerInput::tap_min)>("tap_min"),
                                        typed_field<decltype(TransformerInput::tap_max)>("tap_max"),
                                        typed_field<decltype(TransformerInput::tap_nom)>("tap_nom")},
                             rules::valid_tap_position),
             make_input_rule(std::tuple{typed_field<decltype(TransformerInput::tap_nom)>("tap_nom"),
                                        typed_field<decltype(TransformerInput::tap_min)>("tap_min"),
                                        typed_field<decltype(TransformerInput::tap_max)>("tap_max")},
                             rules::valid_tap_nominal),
             make_input_rule(typed_field<decltype(TransformerInput::tap_size)>("tap_size"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerInput::tap_size)>("tap_size"), rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerInput::tap_size)>("tap_size"),
                             rules::is_greater_than_or_equal_to_zero),
             make_input_rule(typed_field<decltype(TransformerInput::uk_min)>("uk_min"), rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerInput::uk_max)>("uk_max"), rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerInput::uk_min)>("uk_min"), rules::is_between_zero_and_one),
             make_input_rule(typed_field<decltype(TransformerInput::uk_max)>("uk_max"), rules::is_between_zero_and_one),
             make_input_rule(std::tuple{typed_field<decltype(TransformerInput::uk_min)>("uk_min"),
                                        typed_field<decltype(TransformerInput::pk_min)>("pk_min"),
                                        typed_field<decltype(TransformerInput::uk)>("uk"),
                                        typed_field<decltype(TransformerInput::pk)>("pk"),
                                        typed_field<decltype(TransformerInput::sn)>("sn")},
                             rules::effective_is_greater_or_equal_ratio),
             make_input_rule(std::tuple{typed_field<decltype(TransformerInput::uk_max)>("uk_max"),
                                        typed_field<decltype(TransformerInput::pk_max)>("pk_max"),
                                        typed_field<decltype(TransformerInput::uk)>("uk"),
                                        typed_field<decltype(TransformerInput::pk)>("pk"),
                                        typed_field<decltype(TransformerInput::sn)>("sn")},
                             rules::effective_is_greater_or_equal_ratio),
             make_input_rule(typed_field<decltype(TransformerInput::pk_min)>("pk_min"), rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerInput::pk_min)>("pk_min"),
                             rules::is_greater_than_or_equal_to_zero),
             make_input_rule(typed_field<decltype(TransformerInput::pk_max)>("pk_max"), rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerInput::pk_max)>("pk_max"),
                             rules::is_greater_than_or_equal_to_zero),
             make_input_rule(typed_field<decltype(TransformerInput::r_grounding_from)>("r_grounding_from"),
                             rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerInput::x_grounding_from)>("x_grounding_from"),
                             rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerInput::r_grounding_to)>("r_grounding_to"),
                             rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerInput::x_grounding_to)>("x_grounding_to"),
                             rules::is_finite)},
        .batch_rules = {
            make_update_rule(typed_field<decltype(TransformerUpdate::from_status)>("from_status"), rules::is_boolean),
            make_update_rule(typed_field<decltype(TransformerUpdate::to_status)>("to_status"), rules::is_boolean),
            make_update_rule(std::tuple{typed_field<decltype(TransformerUpdate::tap_pos)>("tap_pos"),
                                        typed_field<decltype(TransformerInput::tap_min)>("tap_min"),
                                        typed_field<decltype(TransformerInput::tap_max)>("tap_max"),
                                        typed_field<decltype(TransformerInput::tap_nom)>("tap_nom")},
                             rules::valid_tap_position)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
