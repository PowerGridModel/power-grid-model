// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

// This header file is automatically generated. DO NOT modify it manually!

// clang-format off
#pragma once

#include "../fields.hpp" // NOLINT
#include "../../auxiliary/input.hpp" // NOLINT


namespace power_grid_model::validation {

template <>
struct fields<BaseInput> {
    static constexpr auto id = typed_field<&BaseInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
};


template <>
struct fields<NodeInput> {
    static constexpr auto id = typed_field<&NodeInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto u_rated = typed_field<&NodeInput::u_rated>("u_rated");
    static_assert(detail::field_has_value_type<double, decltype(u_rated)>);
};


template <>
struct fields<BranchInput> {
    static constexpr auto id = typed_field<&BranchInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto from_node = typed_field<&BranchInput::from_node>("from_node");
    static_assert(detail::field_has_value_type<ID, decltype(from_node)>);
    static constexpr auto to_node = typed_field<&BranchInput::to_node>("to_node");
    static_assert(detail::field_has_value_type<ID, decltype(to_node)>);
    static constexpr auto from_status = typed_field<&BranchInput::from_status>("from_status");
    static_assert(detail::field_has_value_type<IntS, decltype(from_status)>);
    static constexpr auto to_status = typed_field<&BranchInput::to_status>("to_status");
    static_assert(detail::field_has_value_type<IntS, decltype(to_status)>);
};


template <>
struct fields<Branch3Input> {
    static constexpr auto id = typed_field<&Branch3Input::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto node_1 = typed_field<&Branch3Input::node_1>("node_1");
    static_assert(detail::field_has_value_type<ID, decltype(node_1)>);
    static constexpr auto node_2 = typed_field<&Branch3Input::node_2>("node_2");
    static_assert(detail::field_has_value_type<ID, decltype(node_2)>);
    static constexpr auto node_3 = typed_field<&Branch3Input::node_3>("node_3");
    static_assert(detail::field_has_value_type<ID, decltype(node_3)>);
    static constexpr auto status_1 = typed_field<&Branch3Input::status_1>("status_1");
    static_assert(detail::field_has_value_type<IntS, decltype(status_1)>);
    static constexpr auto status_2 = typed_field<&Branch3Input::status_2>("status_2");
    static_assert(detail::field_has_value_type<IntS, decltype(status_2)>);
    static constexpr auto status_3 = typed_field<&Branch3Input::status_3>("status_3");
    static_assert(detail::field_has_value_type<IntS, decltype(status_3)>);
};


template <>
struct fields<SensorInput> {
    static constexpr auto id = typed_field<&SensorInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto measured_object = typed_field<&SensorInput::measured_object>("measured_object");
    static_assert(detail::field_has_value_type<ID, decltype(measured_object)>);
};


template <>
struct fields<ApplianceInput> {
    static constexpr auto id = typed_field<&ApplianceInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto node = typed_field<&ApplianceInput::node>("node");
    static_assert(detail::field_has_value_type<ID, decltype(node)>);
    static constexpr auto status = typed_field<&ApplianceInput::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
};


template <>
struct fields<LineInput> {
    static constexpr auto id = typed_field<&LineInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto from_node = typed_field<&LineInput::from_node>("from_node");
    static_assert(detail::field_has_value_type<ID, decltype(from_node)>);
    static constexpr auto to_node = typed_field<&LineInput::to_node>("to_node");
    static_assert(detail::field_has_value_type<ID, decltype(to_node)>);
    static constexpr auto from_status = typed_field<&LineInput::from_status>("from_status");
    static_assert(detail::field_has_value_type<IntS, decltype(from_status)>);
    static constexpr auto to_status = typed_field<&LineInput::to_status>("to_status");
    static_assert(detail::field_has_value_type<IntS, decltype(to_status)>);
    static constexpr auto r1 = typed_field<&LineInput::r1>("r1");
    static_assert(detail::field_has_value_type<double, decltype(r1)>);
    static constexpr auto x1 = typed_field<&LineInput::x1>("x1");
    static_assert(detail::field_has_value_type<double, decltype(x1)>);
    static constexpr auto c1 = typed_field<&LineInput::c1>("c1");
    static_assert(detail::field_has_value_type<double, decltype(c1)>);
    static constexpr auto tan1 = typed_field<&LineInput::tan1>("tan1");
    static_assert(detail::field_has_value_type<double, decltype(tan1)>);
    static constexpr auto r0 = typed_field<&LineInput::r0>("r0");
    static_assert(detail::field_has_value_type<double, decltype(r0)>);
    static constexpr auto x0 = typed_field<&LineInput::x0>("x0");
    static_assert(detail::field_has_value_type<double, decltype(x0)>);
    static constexpr auto c0 = typed_field<&LineInput::c0>("c0");
    static_assert(detail::field_has_value_type<double, decltype(c0)>);
    static constexpr auto tan0 = typed_field<&LineInput::tan0>("tan0");
    static_assert(detail::field_has_value_type<double, decltype(tan0)>);
    static constexpr auto i_n = typed_field<&LineInput::i_n>("i_n");
    static_assert(detail::field_has_value_type<double, decltype(i_n)>);
};


template <>
struct fields<AsymLineInput> {
    static constexpr auto id = typed_field<&AsymLineInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto from_node = typed_field<&AsymLineInput::from_node>("from_node");
    static_assert(detail::field_has_value_type<ID, decltype(from_node)>);
    static constexpr auto to_node = typed_field<&AsymLineInput::to_node>("to_node");
    static_assert(detail::field_has_value_type<ID, decltype(to_node)>);
    static constexpr auto from_status = typed_field<&AsymLineInput::from_status>("from_status");
    static_assert(detail::field_has_value_type<IntS, decltype(from_status)>);
    static constexpr auto to_status = typed_field<&AsymLineInput::to_status>("to_status");
    static_assert(detail::field_has_value_type<IntS, decltype(to_status)>);
    static constexpr auto r_aa = typed_field<&AsymLineInput::r_aa>("r_aa");
    static_assert(detail::field_has_value_type<double, decltype(r_aa)>);
    static constexpr auto r_ba = typed_field<&AsymLineInput::r_ba>("r_ba");
    static_assert(detail::field_has_value_type<double, decltype(r_ba)>);
    static constexpr auto r_bb = typed_field<&AsymLineInput::r_bb>("r_bb");
    static_assert(detail::field_has_value_type<double, decltype(r_bb)>);
    static constexpr auto r_ca = typed_field<&AsymLineInput::r_ca>("r_ca");
    static_assert(detail::field_has_value_type<double, decltype(r_ca)>);
    static constexpr auto r_cb = typed_field<&AsymLineInput::r_cb>("r_cb");
    static_assert(detail::field_has_value_type<double, decltype(r_cb)>);
    static constexpr auto r_cc = typed_field<&AsymLineInput::r_cc>("r_cc");
    static_assert(detail::field_has_value_type<double, decltype(r_cc)>);
    static constexpr auto r_na = typed_field<&AsymLineInput::r_na>("r_na");
    static_assert(detail::field_has_value_type<double, decltype(r_na)>);
    static constexpr auto r_nb = typed_field<&AsymLineInput::r_nb>("r_nb");
    static_assert(detail::field_has_value_type<double, decltype(r_nb)>);
    static constexpr auto r_nc = typed_field<&AsymLineInput::r_nc>("r_nc");
    static_assert(detail::field_has_value_type<double, decltype(r_nc)>);
    static constexpr auto r_nn = typed_field<&AsymLineInput::r_nn>("r_nn");
    static_assert(detail::field_has_value_type<double, decltype(r_nn)>);
    static constexpr auto x_aa = typed_field<&AsymLineInput::x_aa>("x_aa");
    static_assert(detail::field_has_value_type<double, decltype(x_aa)>);
    static constexpr auto x_ba = typed_field<&AsymLineInput::x_ba>("x_ba");
    static_assert(detail::field_has_value_type<double, decltype(x_ba)>);
    static constexpr auto x_bb = typed_field<&AsymLineInput::x_bb>("x_bb");
    static_assert(detail::field_has_value_type<double, decltype(x_bb)>);
    static constexpr auto x_ca = typed_field<&AsymLineInput::x_ca>("x_ca");
    static_assert(detail::field_has_value_type<double, decltype(x_ca)>);
    static constexpr auto x_cb = typed_field<&AsymLineInput::x_cb>("x_cb");
    static_assert(detail::field_has_value_type<double, decltype(x_cb)>);
    static constexpr auto x_cc = typed_field<&AsymLineInput::x_cc>("x_cc");
    static_assert(detail::field_has_value_type<double, decltype(x_cc)>);
    static constexpr auto x_na = typed_field<&AsymLineInput::x_na>("x_na");
    static_assert(detail::field_has_value_type<double, decltype(x_na)>);
    static constexpr auto x_nb = typed_field<&AsymLineInput::x_nb>("x_nb");
    static_assert(detail::field_has_value_type<double, decltype(x_nb)>);
    static constexpr auto x_nc = typed_field<&AsymLineInput::x_nc>("x_nc");
    static_assert(detail::field_has_value_type<double, decltype(x_nc)>);
    static constexpr auto x_nn = typed_field<&AsymLineInput::x_nn>("x_nn");
    static_assert(detail::field_has_value_type<double, decltype(x_nn)>);
    static constexpr auto c_aa = typed_field<&AsymLineInput::c_aa>("c_aa");
    static_assert(detail::field_has_value_type<double, decltype(c_aa)>);
    static constexpr auto c_ba = typed_field<&AsymLineInput::c_ba>("c_ba");
    static_assert(detail::field_has_value_type<double, decltype(c_ba)>);
    static constexpr auto c_bb = typed_field<&AsymLineInput::c_bb>("c_bb");
    static_assert(detail::field_has_value_type<double, decltype(c_bb)>);
    static constexpr auto c_ca = typed_field<&AsymLineInput::c_ca>("c_ca");
    static_assert(detail::field_has_value_type<double, decltype(c_ca)>);
    static constexpr auto c_cb = typed_field<&AsymLineInput::c_cb>("c_cb");
    static_assert(detail::field_has_value_type<double, decltype(c_cb)>);
    static constexpr auto c_cc = typed_field<&AsymLineInput::c_cc>("c_cc");
    static_assert(detail::field_has_value_type<double, decltype(c_cc)>);
    static constexpr auto c0 = typed_field<&AsymLineInput::c0>("c0");
    static_assert(detail::field_has_value_type<double, decltype(c0)>);
    static constexpr auto c1 = typed_field<&AsymLineInput::c1>("c1");
    static_assert(detail::field_has_value_type<double, decltype(c1)>);
    static constexpr auto i_n = typed_field<&AsymLineInput::i_n>("i_n");
    static_assert(detail::field_has_value_type<double, decltype(i_n)>);
};


template <>
struct fields<GenericBranchInput> {
    static constexpr auto id = typed_field<&GenericBranchInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto from_node = typed_field<&GenericBranchInput::from_node>("from_node");
    static_assert(detail::field_has_value_type<ID, decltype(from_node)>);
    static constexpr auto to_node = typed_field<&GenericBranchInput::to_node>("to_node");
    static_assert(detail::field_has_value_type<ID, decltype(to_node)>);
    static constexpr auto from_status = typed_field<&GenericBranchInput::from_status>("from_status");
    static_assert(detail::field_has_value_type<IntS, decltype(from_status)>);
    static constexpr auto to_status = typed_field<&GenericBranchInput::to_status>("to_status");
    static_assert(detail::field_has_value_type<IntS, decltype(to_status)>);
    static constexpr auto r1 = typed_field<&GenericBranchInput::r1>("r1");
    static_assert(detail::field_has_value_type<double, decltype(r1)>);
    static constexpr auto x1 = typed_field<&GenericBranchInput::x1>("x1");
    static_assert(detail::field_has_value_type<double, decltype(x1)>);
    static constexpr auto g1 = typed_field<&GenericBranchInput::g1>("g1");
    static_assert(detail::field_has_value_type<double, decltype(g1)>);
    static constexpr auto b1 = typed_field<&GenericBranchInput::b1>("b1");
    static_assert(detail::field_has_value_type<double, decltype(b1)>);
    static constexpr auto k = typed_field<&GenericBranchInput::k>("k");
    static_assert(detail::field_has_value_type<double, decltype(k)>);
    static constexpr auto theta = typed_field<&GenericBranchInput::theta>("theta");
    static_assert(detail::field_has_value_type<double, decltype(theta)>);
    static constexpr auto sn = typed_field<&GenericBranchInput::sn>("sn");
    static_assert(detail::field_has_value_type<double, decltype(sn)>);
};


template <>
struct fields<LinkInput> {
    static constexpr auto id = typed_field<&LinkInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto from_node = typed_field<&LinkInput::from_node>("from_node");
    static_assert(detail::field_has_value_type<ID, decltype(from_node)>);
    static constexpr auto to_node = typed_field<&LinkInput::to_node>("to_node");
    static_assert(detail::field_has_value_type<ID, decltype(to_node)>);
    static constexpr auto from_status = typed_field<&LinkInput::from_status>("from_status");
    static_assert(detail::field_has_value_type<IntS, decltype(from_status)>);
    static constexpr auto to_status = typed_field<&LinkInput::to_status>("to_status");
    static_assert(detail::field_has_value_type<IntS, decltype(to_status)>);
};


template <>
struct fields<TransformerInput> {
    static constexpr auto id = typed_field<&TransformerInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto from_node = typed_field<&TransformerInput::from_node>("from_node");
    static_assert(detail::field_has_value_type<ID, decltype(from_node)>);
    static constexpr auto to_node = typed_field<&TransformerInput::to_node>("to_node");
    static_assert(detail::field_has_value_type<ID, decltype(to_node)>);
    static constexpr auto from_status = typed_field<&TransformerInput::from_status>("from_status");
    static_assert(detail::field_has_value_type<IntS, decltype(from_status)>);
    static constexpr auto to_status = typed_field<&TransformerInput::to_status>("to_status");
    static_assert(detail::field_has_value_type<IntS, decltype(to_status)>);
    static constexpr auto u1 = typed_field<&TransformerInput::u1>("u1");
    static_assert(detail::field_has_value_type<double, decltype(u1)>);
    static constexpr auto u2 = typed_field<&TransformerInput::u2>("u2");
    static_assert(detail::field_has_value_type<double, decltype(u2)>);
    static constexpr auto sn = typed_field<&TransformerInput::sn>("sn");
    static_assert(detail::field_has_value_type<double, decltype(sn)>);
    static constexpr auto uk = typed_field<&TransformerInput::uk>("uk");
    static_assert(detail::field_has_value_type<double, decltype(uk)>);
    static constexpr auto pk = typed_field<&TransformerInput::pk>("pk");
    static_assert(detail::field_has_value_type<double, decltype(pk)>);
    static constexpr auto i0 = typed_field<&TransformerInput::i0>("i0");
    static_assert(detail::field_has_value_type<double, decltype(i0)>);
    static constexpr auto p0 = typed_field<&TransformerInput::p0>("p0");
    static_assert(detail::field_has_value_type<double, decltype(p0)>);
    static constexpr auto i0_zero_sequence = typed_field<&TransformerInput::i0_zero_sequence>("i0_zero_sequence");
    static_assert(detail::field_has_value_type<double, decltype(i0_zero_sequence)>);
    static constexpr auto p0_zero_sequence = typed_field<&TransformerInput::p0_zero_sequence>("p0_zero_sequence");
    static_assert(detail::field_has_value_type<double, decltype(p0_zero_sequence)>);
    static constexpr auto winding_from = typed_field<&TransformerInput::winding_from>("winding_from");
    static_assert(detail::field_has_value_type<WindingType, decltype(winding_from)>);
    static constexpr auto winding_to = typed_field<&TransformerInput::winding_to>("winding_to");
    static_assert(detail::field_has_value_type<WindingType, decltype(winding_to)>);
    static constexpr auto clock = typed_field<&TransformerInput::clock>("clock");
    static_assert(detail::field_has_value_type<IntS, decltype(clock)>);
    static constexpr auto tap_side = typed_field<&TransformerInput::tap_side>("tap_side");
    static_assert(detail::field_has_value_type<BranchSide, decltype(tap_side)>);
    static constexpr auto tap_pos = typed_field<&TransformerInput::tap_pos>("tap_pos");
    static_assert(detail::field_has_value_type<IntS, decltype(tap_pos)>);
    static constexpr auto tap_min = typed_field<&TransformerInput::tap_min>("tap_min");
    static_assert(detail::field_has_value_type<IntS, decltype(tap_min)>);
    static constexpr auto tap_max = typed_field<&TransformerInput::tap_max>("tap_max");
    static_assert(detail::field_has_value_type<IntS, decltype(tap_max)>);
    static constexpr auto tap_nom = typed_field<&TransformerInput::tap_nom>("tap_nom");
    static_assert(detail::field_has_value_type<IntS, decltype(tap_nom)>);
    static constexpr auto tap_size = typed_field<&TransformerInput::tap_size>("tap_size");
    static_assert(detail::field_has_value_type<double, decltype(tap_size)>);
    static constexpr auto uk_min = typed_field<&TransformerInput::uk_min>("uk_min");
    static_assert(detail::field_has_value_type<double, decltype(uk_min)>);
    static constexpr auto uk_max = typed_field<&TransformerInput::uk_max>("uk_max");
    static_assert(detail::field_has_value_type<double, decltype(uk_max)>);
    static constexpr auto pk_min = typed_field<&TransformerInput::pk_min>("pk_min");
    static_assert(detail::field_has_value_type<double, decltype(pk_min)>);
    static constexpr auto pk_max = typed_field<&TransformerInput::pk_max>("pk_max");
    static_assert(detail::field_has_value_type<double, decltype(pk_max)>);
    static constexpr auto r_grounding_from = typed_field<&TransformerInput::r_grounding_from>("r_grounding_from");
    static_assert(detail::field_has_value_type<double, decltype(r_grounding_from)>);
    static constexpr auto x_grounding_from = typed_field<&TransformerInput::x_grounding_from>("x_grounding_from");
    static_assert(detail::field_has_value_type<double, decltype(x_grounding_from)>);
    static constexpr auto r_grounding_to = typed_field<&TransformerInput::r_grounding_to>("r_grounding_to");
    static_assert(detail::field_has_value_type<double, decltype(r_grounding_to)>);
    static constexpr auto x_grounding_to = typed_field<&TransformerInput::x_grounding_to>("x_grounding_to");
    static_assert(detail::field_has_value_type<double, decltype(x_grounding_to)>);
};


template <>
struct fields<ThreeWindingTransformerInput> {
    static constexpr auto id = typed_field<&ThreeWindingTransformerInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto node_1 = typed_field<&ThreeWindingTransformerInput::node_1>("node_1");
    static_assert(detail::field_has_value_type<ID, decltype(node_1)>);
    static constexpr auto node_2 = typed_field<&ThreeWindingTransformerInput::node_2>("node_2");
    static_assert(detail::field_has_value_type<ID, decltype(node_2)>);
    static constexpr auto node_3 = typed_field<&ThreeWindingTransformerInput::node_3>("node_3");
    static_assert(detail::field_has_value_type<ID, decltype(node_3)>);
    static constexpr auto status_1 = typed_field<&ThreeWindingTransformerInput::status_1>("status_1");
    static_assert(detail::field_has_value_type<IntS, decltype(status_1)>);
    static constexpr auto status_2 = typed_field<&ThreeWindingTransformerInput::status_2>("status_2");
    static_assert(detail::field_has_value_type<IntS, decltype(status_2)>);
    static constexpr auto status_3 = typed_field<&ThreeWindingTransformerInput::status_3>("status_3");
    static_assert(detail::field_has_value_type<IntS, decltype(status_3)>);
    static constexpr auto u1 = typed_field<&ThreeWindingTransformerInput::u1>("u1");
    static_assert(detail::field_has_value_type<double, decltype(u1)>);
    static constexpr auto u2 = typed_field<&ThreeWindingTransformerInput::u2>("u2");
    static_assert(detail::field_has_value_type<double, decltype(u2)>);
    static constexpr auto u3 = typed_field<&ThreeWindingTransformerInput::u3>("u3");
    static_assert(detail::field_has_value_type<double, decltype(u3)>);
    static constexpr auto sn_1 = typed_field<&ThreeWindingTransformerInput::sn_1>("sn_1");
    static_assert(detail::field_has_value_type<double, decltype(sn_1)>);
    static constexpr auto sn_2 = typed_field<&ThreeWindingTransformerInput::sn_2>("sn_2");
    static_assert(detail::field_has_value_type<double, decltype(sn_2)>);
    static constexpr auto sn_3 = typed_field<&ThreeWindingTransformerInput::sn_3>("sn_3");
    static_assert(detail::field_has_value_type<double, decltype(sn_3)>);
    static constexpr auto uk_12 = typed_field<&ThreeWindingTransformerInput::uk_12>("uk_12");
    static_assert(detail::field_has_value_type<double, decltype(uk_12)>);
    static constexpr auto uk_13 = typed_field<&ThreeWindingTransformerInput::uk_13>("uk_13");
    static_assert(detail::field_has_value_type<double, decltype(uk_13)>);
    static constexpr auto uk_23 = typed_field<&ThreeWindingTransformerInput::uk_23>("uk_23");
    static_assert(detail::field_has_value_type<double, decltype(uk_23)>);
    static constexpr auto pk_12 = typed_field<&ThreeWindingTransformerInput::pk_12>("pk_12");
    static_assert(detail::field_has_value_type<double, decltype(pk_12)>);
    static constexpr auto pk_13 = typed_field<&ThreeWindingTransformerInput::pk_13>("pk_13");
    static_assert(detail::field_has_value_type<double, decltype(pk_13)>);
    static constexpr auto pk_23 = typed_field<&ThreeWindingTransformerInput::pk_23>("pk_23");
    static_assert(detail::field_has_value_type<double, decltype(pk_23)>);
    static constexpr auto i0 = typed_field<&ThreeWindingTransformerInput::i0>("i0");
    static_assert(detail::field_has_value_type<double, decltype(i0)>);
    static constexpr auto p0 = typed_field<&ThreeWindingTransformerInput::p0>("p0");
    static_assert(detail::field_has_value_type<double, decltype(p0)>);
    static constexpr auto winding_1 = typed_field<&ThreeWindingTransformerInput::winding_1>("winding_1");
    static_assert(detail::field_has_value_type<WindingType, decltype(winding_1)>);
    static constexpr auto winding_2 = typed_field<&ThreeWindingTransformerInput::winding_2>("winding_2");
    static_assert(detail::field_has_value_type<WindingType, decltype(winding_2)>);
    static constexpr auto winding_3 = typed_field<&ThreeWindingTransformerInput::winding_3>("winding_3");
    static_assert(detail::field_has_value_type<WindingType, decltype(winding_3)>);
    static constexpr auto clock_12 = typed_field<&ThreeWindingTransformerInput::clock_12>("clock_12");
    static_assert(detail::field_has_value_type<IntS, decltype(clock_12)>);
    static constexpr auto clock_13 = typed_field<&ThreeWindingTransformerInput::clock_13>("clock_13");
    static_assert(detail::field_has_value_type<IntS, decltype(clock_13)>);
    static constexpr auto tap_side = typed_field<&ThreeWindingTransformerInput::tap_side>("tap_side");
    static_assert(detail::field_has_value_type<Branch3Side, decltype(tap_side)>);
    static constexpr auto tap_pos = typed_field<&ThreeWindingTransformerInput::tap_pos>("tap_pos");
    static_assert(detail::field_has_value_type<IntS, decltype(tap_pos)>);
    static constexpr auto tap_min = typed_field<&ThreeWindingTransformerInput::tap_min>("tap_min");
    static_assert(detail::field_has_value_type<IntS, decltype(tap_min)>);
    static constexpr auto tap_max = typed_field<&ThreeWindingTransformerInput::tap_max>("tap_max");
    static_assert(detail::field_has_value_type<IntS, decltype(tap_max)>);
    static constexpr auto tap_nom = typed_field<&ThreeWindingTransformerInput::tap_nom>("tap_nom");
    static_assert(detail::field_has_value_type<IntS, decltype(tap_nom)>);
    static constexpr auto tap_size = typed_field<&ThreeWindingTransformerInput::tap_size>("tap_size");
    static_assert(detail::field_has_value_type<double, decltype(tap_size)>);
    static constexpr auto uk_12_min = typed_field<&ThreeWindingTransformerInput::uk_12_min>("uk_12_min");
    static_assert(detail::field_has_value_type<double, decltype(uk_12_min)>);
    static constexpr auto uk_12_max = typed_field<&ThreeWindingTransformerInput::uk_12_max>("uk_12_max");
    static_assert(detail::field_has_value_type<double, decltype(uk_12_max)>);
    static constexpr auto uk_13_min = typed_field<&ThreeWindingTransformerInput::uk_13_min>("uk_13_min");
    static_assert(detail::field_has_value_type<double, decltype(uk_13_min)>);
    static constexpr auto uk_13_max = typed_field<&ThreeWindingTransformerInput::uk_13_max>("uk_13_max");
    static_assert(detail::field_has_value_type<double, decltype(uk_13_max)>);
    static constexpr auto uk_23_min = typed_field<&ThreeWindingTransformerInput::uk_23_min>("uk_23_min");
    static_assert(detail::field_has_value_type<double, decltype(uk_23_min)>);
    static constexpr auto uk_23_max = typed_field<&ThreeWindingTransformerInput::uk_23_max>("uk_23_max");
    static_assert(detail::field_has_value_type<double, decltype(uk_23_max)>);
    static constexpr auto pk_12_min = typed_field<&ThreeWindingTransformerInput::pk_12_min>("pk_12_min");
    static_assert(detail::field_has_value_type<double, decltype(pk_12_min)>);
    static constexpr auto pk_12_max = typed_field<&ThreeWindingTransformerInput::pk_12_max>("pk_12_max");
    static_assert(detail::field_has_value_type<double, decltype(pk_12_max)>);
    static constexpr auto pk_13_min = typed_field<&ThreeWindingTransformerInput::pk_13_min>("pk_13_min");
    static_assert(detail::field_has_value_type<double, decltype(pk_13_min)>);
    static constexpr auto pk_13_max = typed_field<&ThreeWindingTransformerInput::pk_13_max>("pk_13_max");
    static_assert(detail::field_has_value_type<double, decltype(pk_13_max)>);
    static constexpr auto pk_23_min = typed_field<&ThreeWindingTransformerInput::pk_23_min>("pk_23_min");
    static_assert(detail::field_has_value_type<double, decltype(pk_23_min)>);
    static constexpr auto pk_23_max = typed_field<&ThreeWindingTransformerInput::pk_23_max>("pk_23_max");
    static_assert(detail::field_has_value_type<double, decltype(pk_23_max)>);
    static constexpr auto r_grounding_1 = typed_field<&ThreeWindingTransformerInput::r_grounding_1>("r_grounding_1");
    static_assert(detail::field_has_value_type<double, decltype(r_grounding_1)>);
    static constexpr auto x_grounding_1 = typed_field<&ThreeWindingTransformerInput::x_grounding_1>("x_grounding_1");
    static_assert(detail::field_has_value_type<double, decltype(x_grounding_1)>);
    static constexpr auto r_grounding_2 = typed_field<&ThreeWindingTransformerInput::r_grounding_2>("r_grounding_2");
    static_assert(detail::field_has_value_type<double, decltype(r_grounding_2)>);
    static constexpr auto x_grounding_2 = typed_field<&ThreeWindingTransformerInput::x_grounding_2>("x_grounding_2");
    static_assert(detail::field_has_value_type<double, decltype(x_grounding_2)>);
    static constexpr auto r_grounding_3 = typed_field<&ThreeWindingTransformerInput::r_grounding_3>("r_grounding_3");
    static_assert(detail::field_has_value_type<double, decltype(r_grounding_3)>);
    static constexpr auto x_grounding_3 = typed_field<&ThreeWindingTransformerInput::x_grounding_3>("x_grounding_3");
    static_assert(detail::field_has_value_type<double, decltype(x_grounding_3)>);
};


template <>
struct fields<GenericLoadGenInput> {
    static constexpr auto id = typed_field<&GenericLoadGenInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto node = typed_field<&GenericLoadGenInput::node>("node");
    static_assert(detail::field_has_value_type<ID, decltype(node)>);
    static constexpr auto status = typed_field<&GenericLoadGenInput::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
    static constexpr auto type = typed_field<&GenericLoadGenInput::type>("type");
    static_assert(detail::field_has_value_type<LoadGenType, decltype(type)>);
};


template <symmetry_tag sym_type>
struct fields<LoadGenInput<sym_type>> {
    using sym = sym_type;
    static constexpr auto id = typed_field<&LoadGenInput<sym_type>::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto node = typed_field<&LoadGenInput<sym_type>::node>("node");
    static_assert(detail::field_has_value_type<ID, decltype(node)>);
    static constexpr auto status = typed_field<&LoadGenInput<sym_type>::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
    static constexpr auto type = typed_field<&LoadGenInput<sym_type>::type>("type");
    static_assert(detail::field_has_value_type<LoadGenType, decltype(type)>);
    static constexpr auto p_specified = typed_field<&LoadGenInput<sym_type>::p_specified>("p_specified");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(p_specified)>);
    static constexpr auto q_specified = typed_field<&LoadGenInput<sym_type>::q_specified>("q_specified");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(q_specified)>);
};


template <>
struct fields<ShuntInput> {
    static constexpr auto id = typed_field<&ShuntInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto node = typed_field<&ShuntInput::node>("node");
    static_assert(detail::field_has_value_type<ID, decltype(node)>);
    static constexpr auto status = typed_field<&ShuntInput::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
    static constexpr auto g1 = typed_field<&ShuntInput::g1>("g1");
    static_assert(detail::field_has_value_type<double, decltype(g1)>);
    static constexpr auto b1 = typed_field<&ShuntInput::b1>("b1");
    static_assert(detail::field_has_value_type<double, decltype(b1)>);
    static constexpr auto g0 = typed_field<&ShuntInput::g0>("g0");
    static_assert(detail::field_has_value_type<double, decltype(g0)>);
    static constexpr auto b0 = typed_field<&ShuntInput::b0>("b0");
    static_assert(detail::field_has_value_type<double, decltype(b0)>);
};


template <>
struct fields<SourceInput> {
    static constexpr auto id = typed_field<&SourceInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto node = typed_field<&SourceInput::node>("node");
    static_assert(detail::field_has_value_type<ID, decltype(node)>);
    static constexpr auto status = typed_field<&SourceInput::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
    static constexpr auto u_ref = typed_field<&SourceInput::u_ref>("u_ref");
    static_assert(detail::field_has_value_type<double, decltype(u_ref)>);
    static constexpr auto u_ref_angle = typed_field<&SourceInput::u_ref_angle>("u_ref_angle");
    static_assert(detail::field_has_value_type<double, decltype(u_ref_angle)>);
    static constexpr auto sk = typed_field<&SourceInput::sk>("sk");
    static_assert(detail::field_has_value_type<double, decltype(sk)>);
    static constexpr auto rx_ratio = typed_field<&SourceInput::rx_ratio>("rx_ratio");
    static_assert(detail::field_has_value_type<double, decltype(rx_ratio)>);
    static constexpr auto z01_ratio = typed_field<&SourceInput::z01_ratio>("z01_ratio");
    static_assert(detail::field_has_value_type<double, decltype(z01_ratio)>);
};


template <>
struct fields<GenericVoltageSensorInput> {
    static constexpr auto id = typed_field<&GenericVoltageSensorInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto measured_object = typed_field<&GenericVoltageSensorInput::measured_object>("measured_object");
    static_assert(detail::field_has_value_type<ID, decltype(measured_object)>);
    static constexpr auto u_sigma = typed_field<&GenericVoltageSensorInput::u_sigma>("u_sigma");
    static_assert(detail::field_has_value_type<double, decltype(u_sigma)>);
};


template <symmetry_tag sym_type>
struct fields<VoltageSensorInput<sym_type>> {
    using sym = sym_type;
    static constexpr auto id = typed_field<&VoltageSensorInput<sym_type>::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto measured_object = typed_field<&VoltageSensorInput<sym_type>::measured_object>("measured_object");
    static_assert(detail::field_has_value_type<ID, decltype(measured_object)>);
    static constexpr auto u_sigma = typed_field<&VoltageSensorInput<sym_type>::u_sigma>("u_sigma");
    static_assert(detail::field_has_value_type<double, decltype(u_sigma)>);
    static constexpr auto u_measured = typed_field<&VoltageSensorInput<sym_type>::u_measured>("u_measured");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(u_measured)>);
    static constexpr auto u_angle_measured = typed_field<&VoltageSensorInput<sym_type>::u_angle_measured>("u_angle_measured");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(u_angle_measured)>);
};


template <>
struct fields<GenericPowerSensorInput> {
    static constexpr auto id = typed_field<&GenericPowerSensorInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto measured_object = typed_field<&GenericPowerSensorInput::measured_object>("measured_object");
    static_assert(detail::field_has_value_type<ID, decltype(measured_object)>);
    static constexpr auto measured_terminal_type = typed_field<&GenericPowerSensorInput::measured_terminal_type>("measured_terminal_type");
    static_assert(detail::field_has_value_type<MeasuredTerminalType, decltype(measured_terminal_type)>);
    static constexpr auto power_sigma = typed_field<&GenericPowerSensorInput::power_sigma>("power_sigma");
    static_assert(detail::field_has_value_type<double, decltype(power_sigma)>);
};


template <symmetry_tag sym_type>
struct fields<PowerSensorInput<sym_type>> {
    using sym = sym_type;
    static constexpr auto id = typed_field<&PowerSensorInput<sym_type>::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto measured_object = typed_field<&PowerSensorInput<sym_type>::measured_object>("measured_object");
    static_assert(detail::field_has_value_type<ID, decltype(measured_object)>);
    static constexpr auto measured_terminal_type = typed_field<&PowerSensorInput<sym_type>::measured_terminal_type>("measured_terminal_type");
    static_assert(detail::field_has_value_type<MeasuredTerminalType, decltype(measured_terminal_type)>);
    static constexpr auto power_sigma = typed_field<&PowerSensorInput<sym_type>::power_sigma>("power_sigma");
    static_assert(detail::field_has_value_type<double, decltype(power_sigma)>);
    static constexpr auto p_measured = typed_field<&PowerSensorInput<sym_type>::p_measured>("p_measured");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(p_measured)>);
    static constexpr auto q_measured = typed_field<&PowerSensorInput<sym_type>::q_measured>("q_measured");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(q_measured)>);
    static constexpr auto p_sigma = typed_field<&PowerSensorInput<sym_type>::p_sigma>("p_sigma");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(p_sigma)>);
    static constexpr auto q_sigma = typed_field<&PowerSensorInput<sym_type>::q_sigma>("q_sigma");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(q_sigma)>);
};


template <>
struct fields<FaultInput> {
    static constexpr auto id = typed_field<&FaultInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto status = typed_field<&FaultInput::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
    static constexpr auto fault_type = typed_field<&FaultInput::fault_type>("fault_type");
    static_assert(detail::field_has_value_type<FaultType, decltype(fault_type)>);
    static constexpr auto fault_phase = typed_field<&FaultInput::fault_phase>("fault_phase");
    static_assert(detail::field_has_value_type<FaultPhase, decltype(fault_phase)>);
    static constexpr auto fault_object = typed_field<&FaultInput::fault_object>("fault_object");
    static_assert(detail::field_has_value_type<ID, decltype(fault_object)>);
    static constexpr auto r_f = typed_field<&FaultInput::r_f>("r_f");
    static_assert(detail::field_has_value_type<double, decltype(r_f)>);
    static constexpr auto x_f = typed_field<&FaultInput::x_f>("x_f");
    static_assert(detail::field_has_value_type<double, decltype(x_f)>);
};


template <>
struct fields<RegulatorInput> {
    static constexpr auto id = typed_field<&RegulatorInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto regulated_object = typed_field<&RegulatorInput::regulated_object>("regulated_object");
    static_assert(detail::field_has_value_type<ID, decltype(regulated_object)>);
    static constexpr auto status = typed_field<&RegulatorInput::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
};


template <>
struct fields<TransformerTapRegulatorInput> {
    static constexpr auto id = typed_field<&TransformerTapRegulatorInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto regulated_object = typed_field<&TransformerTapRegulatorInput::regulated_object>("regulated_object");
    static_assert(detail::field_has_value_type<ID, decltype(regulated_object)>);
    static constexpr auto status = typed_field<&TransformerTapRegulatorInput::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
    static constexpr auto control_side = typed_field<&TransformerTapRegulatorInput::control_side>("control_side");
    static_assert(detail::field_has_value_type<ControlSide, decltype(control_side)>);
    static constexpr auto u_set = typed_field<&TransformerTapRegulatorInput::u_set>("u_set");
    static_assert(detail::field_has_value_type<double, decltype(u_set)>);
    static constexpr auto u_band = typed_field<&TransformerTapRegulatorInput::u_band>("u_band");
    static_assert(detail::field_has_value_type<double, decltype(u_band)>);
    static constexpr auto line_drop_compensation_r = typed_field<&TransformerTapRegulatorInput::line_drop_compensation_r>("line_drop_compensation_r");
    static_assert(detail::field_has_value_type<double, decltype(line_drop_compensation_r)>);
    static constexpr auto line_drop_compensation_x = typed_field<&TransformerTapRegulatorInput::line_drop_compensation_x>("line_drop_compensation_x");
    static_assert(detail::field_has_value_type<double, decltype(line_drop_compensation_x)>);
};


template <>
struct fields<VoltageRegulatorInput> {
    static constexpr auto id = typed_field<&VoltageRegulatorInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto regulated_object = typed_field<&VoltageRegulatorInput::regulated_object>("regulated_object");
    static_assert(detail::field_has_value_type<ID, decltype(regulated_object)>);
    static constexpr auto status = typed_field<&VoltageRegulatorInput::status>("status");
    static_assert(detail::field_has_value_type<IntS, decltype(status)>);
    static constexpr auto u_ref = typed_field<&VoltageRegulatorInput::u_ref>("u_ref");
    static_assert(detail::field_has_value_type<double, decltype(u_ref)>);
    static constexpr auto q_min = typed_field<&VoltageRegulatorInput::q_min>("q_min");
    static_assert(detail::field_has_value_type<double, decltype(q_min)>);
    static constexpr auto q_max = typed_field<&VoltageRegulatorInput::q_max>("q_max");
    static_assert(detail::field_has_value_type<double, decltype(q_max)>);
};


template <>
struct fields<GenericCurrentSensorInput> {
    static constexpr auto id = typed_field<&GenericCurrentSensorInput::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto measured_object = typed_field<&GenericCurrentSensorInput::measured_object>("measured_object");
    static_assert(detail::field_has_value_type<ID, decltype(measured_object)>);
    static constexpr auto measured_terminal_type = typed_field<&GenericCurrentSensorInput::measured_terminal_type>("measured_terminal_type");
    static_assert(detail::field_has_value_type<MeasuredTerminalType, decltype(measured_terminal_type)>);
    static constexpr auto angle_measurement_type = typed_field<&GenericCurrentSensorInput::angle_measurement_type>("angle_measurement_type");
    static_assert(detail::field_has_value_type<AngleMeasurementType, decltype(angle_measurement_type)>);
    static constexpr auto i_sigma = typed_field<&GenericCurrentSensorInput::i_sigma>("i_sigma");
    static_assert(detail::field_has_value_type<double, decltype(i_sigma)>);
    static constexpr auto i_angle_sigma = typed_field<&GenericCurrentSensorInput::i_angle_sigma>("i_angle_sigma");
    static_assert(detail::field_has_value_type<double, decltype(i_angle_sigma)>);
};


template <symmetry_tag sym_type>
struct fields<CurrentSensorInput<sym_type>> {
    using sym = sym_type;
    static constexpr auto id = typed_field<&CurrentSensorInput<sym_type>::id>("id");
    static_assert(detail::field_has_value_type<ID, decltype(id)>);
    static constexpr auto measured_object = typed_field<&CurrentSensorInput<sym_type>::measured_object>("measured_object");
    static_assert(detail::field_has_value_type<ID, decltype(measured_object)>);
    static constexpr auto measured_terminal_type = typed_field<&CurrentSensorInput<sym_type>::measured_terminal_type>("measured_terminal_type");
    static_assert(detail::field_has_value_type<MeasuredTerminalType, decltype(measured_terminal_type)>);
    static constexpr auto angle_measurement_type = typed_field<&CurrentSensorInput<sym_type>::angle_measurement_type>("angle_measurement_type");
    static_assert(detail::field_has_value_type<AngleMeasurementType, decltype(angle_measurement_type)>);
    static constexpr auto i_sigma = typed_field<&CurrentSensorInput<sym_type>::i_sigma>("i_sigma");
    static_assert(detail::field_has_value_type<double, decltype(i_sigma)>);
    static constexpr auto i_angle_sigma = typed_field<&CurrentSensorInput<sym_type>::i_angle_sigma>("i_angle_sigma");
    static_assert(detail::field_has_value_type<double, decltype(i_angle_sigma)>);
    static constexpr auto i_measured = typed_field<&CurrentSensorInput<sym_type>::i_measured>("i_measured");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(i_measured)>);
    static constexpr auto i_angle_measured = typed_field<&CurrentSensorInput<sym_type>::i_angle_measured>("i_angle_measured");
    static_assert(detail::field_has_value_type<RealValue<sym>, decltype(i_angle_measured)>);
};

} // namespace power_grid_model::validation

// clang-format on
