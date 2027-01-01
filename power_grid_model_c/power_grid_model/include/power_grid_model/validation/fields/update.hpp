// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

// This header file is automatically generated. DO NOT modify it manually!

// clang-format off
#pragma once

#include "../fields.hpp" // NOLINT
#include "../../auxiliary/update.hpp" // NOLINT


namespace power_grid_model::validation {

template <>
struct fields<BaseUpdate> {
    static constexpr auto id = typed_field<&BaseUpdate::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
};


template <>
struct fields<BranchUpdate> {
    static constexpr auto id = typed_field<&BranchUpdate::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto from_status = typed_field<&BranchUpdate::from_status>("from_status");
    static_assert(detail::field_has_value_type<IntS, decltype(from_status)>);
    static constexpr auto to_status = typed_field<&BranchUpdate::to_status>("to_status");
    static_assert(detail::field_has_value_type<IntS, decltype(to_status)>);
};


template <>
struct fields<Branch3Update> {
    static constexpr auto id = typed_field<&Branch3Update::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto status_1 = typed_field<&Branch3Update::status_1>("status_1");
    static_assert(detail::field_has_value_type<IntS, decltype(status_1)>);
    static constexpr auto status_2 = typed_field<&Branch3Update::status_2>("status_2");
    static_assert(detail::field_has_value_type<IntS, decltype(status_2)>);
    static constexpr auto status_3 = typed_field<&Branch3Update::status_3>("status_3");
    static_assert(detail::field_has_value_type<IntS, decltype(status_3)>);
};


template <>
struct fields<ApplianceUpdate> {
    static constexpr auto id = typed_field<&ApplianceUpdate::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto status = typed_field<&ApplianceUpdate::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
};


template <>
struct fields<TransformerUpdate> {
    static constexpr auto id = typed_field<&TransformerUpdate::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto from_status = typed_field<&TransformerUpdate::from_status>("from_status");
    static_assert(detail::field_has_value_type<IntS, decltype(from_status)>);
    static constexpr auto to_status = typed_field<&TransformerUpdate::to_status>("to_status");
    static_assert(detail::field_has_value_type<IntS, decltype(to_status)>);
    static constexpr auto tap_pos = typed_field<&TransformerUpdate::tap_pos>("tap_pos");
    static_assert(detail::field_has_value_type<IntS, decltype(tap_pos)>);
};


template <>
struct fields<ThreeWindingTransformerUpdate> {
    static constexpr auto id = typed_field<&ThreeWindingTransformerUpdate::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto status_1 = typed_field<&ThreeWindingTransformerUpdate::status_1>("status_1");
    static_assert(detail::field_has_value_type<IntS, decltype(status_1)>);
    static constexpr auto status_2 = typed_field<&ThreeWindingTransformerUpdate::status_2>("status_2");
    static_assert(detail::field_has_value_type<IntS, decltype(status_2)>);
    static constexpr auto status_3 = typed_field<&ThreeWindingTransformerUpdate::status_3>("status_3");
    static_assert(detail::field_has_value_type<IntS, decltype(status_3)>);
    static constexpr auto tap_pos = typed_field<&ThreeWindingTransformerUpdate::tap_pos>("tap_pos");
    static_assert(detail::field_has_value_type<IntS, decltype(tap_pos)>);
};


template <symmetry_tag sym_type>
struct fields<LoadGenUpdate<sym_type>> {
    using sym = sym_type;
    static constexpr auto id = typed_field<&LoadGenUpdate<sym_type>::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto status = typed_field<&LoadGenUpdate<sym_type>::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
    static constexpr auto p_specified = typed_field<&LoadGenUpdate<sym_type>::p_specified>("p_specified");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(p_specified)>);
    static constexpr auto q_specified = typed_field<&LoadGenUpdate<sym_type>::q_specified>("q_specified");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(q_specified)>);
};


template <>
struct fields<SourceUpdate> {
    static constexpr auto id = typed_field<&SourceUpdate::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto status = typed_field<&SourceUpdate::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
    static constexpr auto u_ref = typed_field<&SourceUpdate::u_ref>("u_ref");
    static_assert(detail::field_has_value_type<double, decltype(u_ref)>);
    static constexpr auto u_ref_angle = typed_field<&SourceUpdate::u_ref_angle>("u_ref_angle");
    static_assert(detail::field_has_value_type<double, decltype(u_ref_angle)>);
    static constexpr auto sk = typed_field<&SourceUpdate::sk>("sk");
    static_assert(detail::field_has_value_type<double, decltype(sk)>);
    static constexpr auto rx_ratio = typed_field<&SourceUpdate::rx_ratio>("rx_ratio");
    static_assert(detail::field_has_value_type<double, decltype(rx_ratio)>);
    static constexpr auto z01_ratio = typed_field<&SourceUpdate::z01_ratio>("z01_ratio");
    static_assert(detail::field_has_value_type<double, decltype(z01_ratio)>);
};


template <>
struct fields<ShuntUpdate> {
    static constexpr auto id = typed_field<&ShuntUpdate::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto status = typed_field<&ShuntUpdate::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
    static constexpr auto g1 = typed_field<&ShuntUpdate::g1>("g1");
    static_assert(detail::field_has_value_type<double, decltype(g1)>);
    static constexpr auto b1 = typed_field<&ShuntUpdate::b1>("b1");
    static_assert(detail::field_has_value_type<double, decltype(b1)>);
    static constexpr auto g0 = typed_field<&ShuntUpdate::g0>("g0");
    static_assert(detail::field_has_value_type<double, decltype(g0)>);
    static constexpr auto b0 = typed_field<&ShuntUpdate::b0>("b0");
    static_assert(detail::field_has_value_type<double, decltype(b0)>);
};


template <symmetry_tag sym_type>
struct fields<VoltageSensorUpdate<sym_type>> {
    using sym = sym_type;
    static constexpr auto id = typed_field<&VoltageSensorUpdate<sym_type>::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto u_sigma = typed_field<&VoltageSensorUpdate<sym_type>::u_sigma>("u_sigma");
    static_assert(detail::field_has_value_type<double, decltype(u_sigma)>);
    static constexpr auto u_measured = typed_field<&VoltageSensorUpdate<sym_type>::u_measured>("u_measured");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(u_measured)>);
    static constexpr auto u_angle_measured = typed_field<&VoltageSensorUpdate<sym_type>::u_angle_measured>("u_angle_measured");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(u_angle_measured)>);
};


template <symmetry_tag sym_type>
struct fields<PowerSensorUpdate<sym_type>> {
    using sym = sym_type;
    static constexpr auto id = typed_field<&PowerSensorUpdate<sym_type>::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto power_sigma = typed_field<&PowerSensorUpdate<sym_type>::power_sigma>("power_sigma");
    static_assert(detail::field_has_value_type<double, decltype(power_sigma)>);
    static constexpr auto p_measured = typed_field<&PowerSensorUpdate<sym_type>::p_measured>("p_measured");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(p_measured)>);
    static constexpr auto q_measured = typed_field<&PowerSensorUpdate<sym_type>::q_measured>("q_measured");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(q_measured)>);
    static constexpr auto p_sigma = typed_field<&PowerSensorUpdate<sym_type>::p_sigma>("p_sigma");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(p_sigma)>);
    static constexpr auto q_sigma = typed_field<&PowerSensorUpdate<sym_type>::q_sigma>("q_sigma");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(q_sigma)>);
};


template <>
struct fields<FaultUpdate> {
    static constexpr auto id = typed_field<&FaultUpdate::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto status = typed_field<&FaultUpdate::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
    static constexpr auto fault_type = typed_field<&FaultUpdate::fault_type>("fault_type");
    static_assert(detail::field_has_value_type<FaultType, decltype(fault_type)>);
    static constexpr auto fault_phase = typed_field<&FaultUpdate::fault_phase>("fault_phase");
    static_assert(detail::field_has_value_type<FaultPhase, decltype(fault_phase)>);
    static constexpr auto fault_object = typed_field<&FaultUpdate::fault_object>("fault_object");
    static_assert(detail::field_has_value_type<ID, decltype(fault_object)>);
    static constexpr auto r_f = typed_field<&FaultUpdate::r_f>("r_f");
    static_assert(detail::field_has_value_type<double, decltype(r_f)>);
    static constexpr auto x_f = typed_field<&FaultUpdate::x_f>("x_f");
    static_assert(detail::field_has_value_type<double, decltype(x_f)>);
};


template <>
struct fields<RegulatorUpdate> {
    static constexpr auto id = typed_field<&RegulatorUpdate::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto status = typed_field<&RegulatorUpdate::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
};


template <>
struct fields<TransformerTapRegulatorUpdate> {
    static constexpr auto id = typed_field<&TransformerTapRegulatorUpdate::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto status = typed_field<&TransformerTapRegulatorUpdate::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
    static constexpr auto u_set = typed_field<&TransformerTapRegulatorUpdate::u_set>("u_set");
    static_assert(detail::field_has_value_type<double, decltype(u_set)>);
    static constexpr auto u_band = typed_field<&TransformerTapRegulatorUpdate::u_band>("u_band");
    static_assert(detail::field_has_value_type<double, decltype(u_band)>);
    static constexpr auto line_drop_compensation_r = typed_field<&TransformerTapRegulatorUpdate::line_drop_compensation_r>("line_drop_compensation_r");
    static_assert(detail::field_has_value_type<double, decltype(line_drop_compensation_r)>);
    static constexpr auto line_drop_compensation_x = typed_field<&TransformerTapRegulatorUpdate::line_drop_compensation_x>("line_drop_compensation_x");
    static_assert(detail::field_has_value_type<double, decltype(line_drop_compensation_x)>);
};


template <>
struct fields<VoltageRegulatorUpdate> {
    static constexpr auto id = typed_field<&VoltageRegulatorUpdate::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto status = typed_field<&VoltageRegulatorUpdate::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
    static constexpr auto u_ref = typed_field<&VoltageRegulatorUpdate::u_ref>("u_ref");
    static_assert(detail::field_has_value_type<double, decltype(u_ref)>);
    static constexpr auto q_min = typed_field<&VoltageRegulatorUpdate::q_min>("q_min");
    static_assert(detail::field_has_value_type<double, decltype(q_min)>);
    static constexpr auto q_max = typed_field<&VoltageRegulatorUpdate::q_max>("q_max");
    static_assert(detail::field_has_value_type<double, decltype(q_max)>);
};


template <symmetry_tag sym_type>
struct fields<CurrentSensorUpdate<sym_type>> {
    using sym = sym_type;
    static constexpr auto id = typed_field<&CurrentSensorUpdate<sym_type>::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto i_sigma = typed_field<&CurrentSensorUpdate<sym_type>::i_sigma>("i_sigma");
    static_assert(detail::field_has_value_type<double, decltype(i_sigma)>);
    static constexpr auto i_angle_sigma = typed_field<&CurrentSensorUpdate<sym_type>::i_angle_sigma>("i_angle_sigma");
    static_assert(detail::field_has_value_type<double, decltype(i_angle_sigma)>);
    static constexpr auto i_measured = typed_field<&CurrentSensorUpdate<sym_type>::i_measured>("i_measured");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(i_measured)>);
    static constexpr auto i_angle_measured = typed_field<&CurrentSensorUpdate<sym_type>::i_angle_measured>("i_angle_measured");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(i_angle_measured)>);
};

} // namespace power_grid_model::validation

// clang-format on
