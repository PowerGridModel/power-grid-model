// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../../auxiliary/input.hpp"
#include "../../auxiliary/update.hpp"
#include "../../common/enum.hpp"
#include "../context.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"

#include <array>
#include <span>
#include <string_view>
#include <utility>

namespace power_grid_model::validation::components {

inline ComponentRules const& transformer_tap_regulator_rule_table() {
    using namespace std::string_view_literals;
    using enum ControlSide;
    using ConditionalValidationType::only_power_flow;
    using ControlSidesTableEntry = std::pair<std::string_view, std::span<ControlSide const>>;

    static constexpr std::array regulated_objects{"transformer"sv, "three_winding_transformer"sv};
    static constexpr std::array transformer_control_sides{from, to};
    static constexpr std::array three_winding_transformer_control_sides{side_1, side_2, side_3};
    static constexpr std::array component_to_control_sides{
        ControlSidesTableEntry{"transformer"sv, transformer_control_sides},
        ControlSidesTableEntry{"three_winding_transformer"sv, three_winding_transformer_control_sides},
    };
    static ComponentRules const component_rules{
        .component = "transformer_tap_regulator",
        .input_rules =
            {make_input_rule(typed_field<decltype(TransformerTapRegulatorInput::regulated_object)>("regulated_object"),
                             rules::is_required),
             make_valid_id_rule(
                 typed_field<decltype(TransformerTapRegulatorInput::regulated_object)>("regulated_object"),
                 regulated_objects),
             make_unique_field_rule(
                 typed_field<decltype(TransformerTapRegulatorInput::regulated_object)>("regulated_object")),
             make_input_rule(typed_field<decltype(TransformerTapRegulatorInput::status)>("status"), rules::is_required),
             make_input_rule(typed_field<decltype(TransformerTapRegulatorInput::status)>("status"), rules::is_boolean),
             make_input_rule(typed_field<decltype(TransformerTapRegulatorInput::control_side)>("control_side"),
                             rules::is_required, only_power_flow),
             make_input_rule(typed_field<decltype(TransformerTapRegulatorInput::control_side)>("control_side"),
                             rules::is_enum<ControlSide>),
             make_input_rule(
                 std::tuple{typed_field<decltype(TransformerTapRegulatorInput::control_side)>("control_side"),
                            typed_field<decltype(TransformerTapRegulatorInput::regulated_object)>("regulated_object")},
                 [](ValidationContext const& context) {
                     return rules::AssociatedControlSide{.id_to_component_element_map =
                                                             context.id_to_component_element_map,
                                                         .component_to_control_sides = component_to_control_sides};
                 }),
             make_input_rule(typed_field<decltype(TransformerTapRegulatorInput::u_set)>("u_set"), rules::is_required,
                             only_power_flow),
             make_input_rule(typed_field<decltype(TransformerTapRegulatorInput::u_set)>("u_set"), rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerTapRegulatorInput::u_set)>("u_set"),
                             rules::is_greater_than_or_equal_to_zero),
             make_input_rule(typed_field<decltype(TransformerTapRegulatorInput::u_band)>("u_band"), rules::is_required,
                             only_power_flow),
             make_input_rule(typed_field<decltype(TransformerTapRegulatorInput::u_band)>("u_band"), rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerTapRegulatorInput::u_band)>("u_band"),
                             rules::is_greater_than_zero),
             make_input_rule(typed_field<decltype(TransformerTapRegulatorInput::line_drop_compensation_r)>(
                                 "line_drop_compensation_r"),
                             rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerTapRegulatorInput::line_drop_compensation_r)>(
                                 "line_drop_compensation_r"),
                             rules::is_greater_than_or_equal_to_zero),
             make_input_rule(typed_field<decltype(TransformerTapRegulatorInput::line_drop_compensation_x)>(
                                 "line_drop_compensation_x"),
                             rules::is_finite),
             make_input_rule(typed_field<decltype(TransformerTapRegulatorInput::line_drop_compensation_x)>(
                                 "line_drop_compensation_x"),
                             rules::is_greater_than_or_equal_to_zero)},
        .batch_rules = {
            make_update_rule(typed_field<decltype(TransformerTapRegulatorUpdate::status)>("status"), rules::is_boolean),
            make_update_rule(typed_field<decltype(TransformerTapRegulatorUpdate::u_set)>("u_set"), rules::is_finite),
            make_update_rule(typed_field<decltype(TransformerTapRegulatorUpdate::u_set)>("u_set"),
                             rules::is_greater_than_or_equal_to_zero),
            make_update_rule(typed_field<decltype(TransformerTapRegulatorUpdate::u_band)>("u_band"), rules::is_finite),
            make_update_rule(typed_field<decltype(TransformerTapRegulatorUpdate::u_band)>("u_band"),
                             rules::is_greater_than_zero),
            make_update_rule(typed_field<decltype(TransformerTapRegulatorUpdate::line_drop_compensation_r)>(
                                 "line_drop_compensation_r"),
                             rules::is_finite),
            make_update_rule(typed_field<decltype(TransformerTapRegulatorUpdate::line_drop_compensation_r)>(
                                 "line_drop_compensation_r"),
                             rules::is_greater_than_or_equal_to_zero),
            make_update_rule(typed_field<decltype(TransformerTapRegulatorUpdate::line_drop_compensation_x)>(
                                 "line_drop_compensation_x"),
                             rules::is_finite),
            make_update_rule(typed_field<decltype(TransformerTapRegulatorUpdate::line_drop_compensation_x)>(
                                 "line_drop_compensation_x"),
                             rules::is_greater_than_or_equal_to_zero)}};
    return component_rules;
}

} // namespace power_grid_model::validation::components
