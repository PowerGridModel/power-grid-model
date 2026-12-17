// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include <power_grid_model/component/three_winding_transformer.hpp>
#include <power_grid_model/component/transformer.hpp>

#include <power_grid_model/auxiliary/input.hpp>
#include <power_grid_model/auxiliary/output.hpp>
#include <power_grid_model/auxiliary/update.hpp>
#include <power_grid_model/calculation_parameters.hpp>
#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/enum.hpp>
#include <power_grid_model/common/three_phase_tensor.hpp>
#include <power_grid_model/component/base.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <utility>
#include <vector>

namespace power_grid_model {

using namespace std::complex_literals;

TEST_CASE("Test three winding transformer") {
    ThreeWindingTransformerInput input{.id = 1,
                                       .node_1 = 2,
                                       .node_2 = 3,
                                       .node_3 = 4,
                                       .status_1 = 1,
                                       .status_2 = 1,
                                       .status_3 = 1,
                                       .u1 = 138e3,
                                       .u2 = 69e3,
                                       .u3 = 13.8e3,
                                       .sn_1 = 60e6,
                                       .sn_2 = 50e6,
                                       .sn_3 = 10e6,
                                       .uk_12 = 0.09,
                                       .uk_13 = 0.06,
                                       .uk_23 = 0.03,
                                       .pk_12 = 200e3,
                                       .pk_13 = 150e3,
                                       .pk_23 = 100e3,
                                       .i0 = 0.1,
                                       .p0 = 50e3,
                                       .winding_1 = WindingType::wye_n,
                                       .winding_2 = WindingType::delta,
                                       .winding_3 = WindingType::delta,
                                       .clock_12 = 1,
                                       .clock_13 = 1,
                                       .tap_side = Branch3Side::side_1,
                                       .tap_pos = 2,
                                       .tap_min = -8,
                                       .tap_max = 10,
                                       .tap_nom = 0,
                                       .tap_size = 1380,
                                       .uk_12_min = nan,
                                       .uk_12_max = nan,
                                       .uk_13_min = nan,
                                       .uk_13_max = nan,
                                       .uk_23_min = nan,
                                       .uk_23_max = nan,
                                       .pk_12_min = nan,
                                       .pk_12_max = nan,
                                       .pk_13_min = nan,
                                       .pk_13_max = nan,
                                       .pk_23_min = nan,
                                       .pk_23_max = nan,
                                       .r_grounding_1 = 1.0,
                                       .x_grounding_1 = 4.0,
                                       .r_grounding_2 = nan,
                                       .x_grounding_2 = nan,
                                       .r_grounding_3 = nan,
                                       .x_grounding_3 = nan};

    // Check what transformers should be tested
    std::vector<ThreeWindingTransformer> vec;
    // 0 YN d1 d1
    vec.emplace_back(input, 138e3, 69e3, 13.8e3);
    // 1 d YN1 YN1
    input.winding_1 = WindingType::delta;
    input.winding_2 = WindingType::wye_n;
    input.winding_3 = WindingType::wye_n;
    vec.emplace_back(input, 138e3, 69e3, 13.8e3);
    // 2 YN yn12 d1
    input.winding_1 = WindingType::wye_n;
    input.winding_3 = WindingType::delta;
    input.clock_12 = 12;
    input.r_grounding_2 = 2.0;
    input.x_grounding_2 = 6.0;
    vec.emplace_back(input, 138e3, 69e3, 13.8e3);
    // 3 Yn y12 d1
    input.winding_2 = WindingType::wye;
    vec.emplace_back(input, 138e3, 69e3, 13.8e3);
    // 4 tap max limit and side 2
    input.tap_side = Branch3Side::side_2;
    input.tap_pos = 12;
    vec.emplace_back(input, 138e3, 69e3, 13.8e3);
    // 5 tap min limit and side 3
    input.tap_side = Branch3Side::side_3;
    input.tap_pos = -14;
    vec.emplace_back(input, 138e3, 69e3, 13.8e3);
    // 6 reverse tap
    input.tap_pos = 2;
    input.tap_max = -10;
    input.tap_min = 8;
    vec.emplace_back(input, 138e3, 69e3, 13.8e3);
    // 7 uk,pk min and max
    input.uk_12_min = 0.08;
    input.uk_12_max = 0.09;
    input.uk_13_min = 0.07;
    input.uk_13_max = 0.05;
    input.uk_23_min = 0.02;
    input.uk_23_max = 0.04;
    input.pk_12_min = 180e3;
    input.pk_12_max = 220e3;
    input.pk_13_min = 130e3;
    input.pk_13_max = 170e3;
    input.pk_23_min = 80e3;
    input.pk_23_max = 120e3;
    vec.emplace_back(input, 138e3, 69e3, 13.8e3);

    SUBCASE("Test getters") {
        CHECK(vec[0].tap_pos() == 2);
        CHECK(vec[0].tap_side() == Branch3Side::side_1);
        CHECK(vec[0].tap_min() == -8);
        CHECK(vec[0].tap_max() == 10);
        CHECK(vec[0].tap_nom() == 0);
        CHECK(vec[0].i0_zero_sequence() == doctest::Approx(0.1));
        CHECK(vec[0].p0_zero_sequence() == doctest::Approx(50e3));
        ThreeWindingTransformerInput explicit_zero_sequence = input;
        explicit_zero_sequence.i0_zero_sequence = 0.0;
        explicit_zero_sequence.p0_zero_sequence = 0.0;
        ThreeWindingTransformer const explicit_transformer{explicit_zero_sequence, 138e3, 69e3, 13.8e3};
        CHECK(explicit_transformer.i0_zero_sequence() == 0.0);
        CHECK(explicit_transformer.p0_zero_sequence() == 0.0);
    }

    for (ThreeWindingTransformer const& transformer3 : vec) {
        CHECK(transformer3.math_model_type() == ComponentType::branch3);
    }

    double const uk_t1 = 0.5 * (0.09 / 50 + 0.06 / 10 - 0.03 / 10) * 60;
    double const uk_t2 = 0.5 * (0.09 / 50 - 0.06 / 10 + 0.03 / 10) * 50;
    double const uk_t3 = 0.5 * (-0.09 / 50 + 0.06 / 10 + 0.03 / 10) * 10;

    double const pk_t1 = 0.5 * (200e3 / 50 / 50 + 150e3 / 10 / 10 - 100e3 / 10 / 10) * 60 * 60;
    double const pk_t2 = 0.5 * (200e3 / 50 / 50 - 150e3 / 10 / 10 + 100e3 / 10 / 10) * 50 * 50;
    double const pk_t3 = 0.5 * (-200e3 / 50 / 50 + 150e3 / 10 / 10 + 100e3 / 10 / 10) * 10 * 10;

    double const u_t1 = 138e3 + 1 * 2 * 1380;

    // ********************
    double const base_i_1 = base_power_3p / 138e3 / sqrt3;
    double const base_i_2 = base_power_3p / 69e3 / sqrt3;
    double const base_i_3 = base_power_3p / 13.8e3 / sqrt3;

    // add for reverse tap and different side taps

    // Add test for grounding too

    TransformerInput T1_input{.id = 2,
                              .from_node = 0,
                              .to_node = 1,
                              .from_status = 1,
                              .to_status = 1,
                              .u1 = u_t1,
                              .u2 = u_t1,
                              .sn = 60e6,
                              .uk = uk_t1,
                              .pk = pk_t1,
                              .i0 = 0.1,
                              .p0 = 50e3,
                              .i0_zero_sequence = 0.0,
                              .p0_zero_sequence = 0.0,
                              .winding_from = WindingType::wye_n,
                              .winding_to = WindingType::wye_n,
                              .clock = 0,
                              .tap_side = BranchSide::from,
                              .tap_pos = 0,
                              .tap_min = 0,
                              .tap_max = 0,
                              .tap_nom = 0,
                              .tap_size = 0.0,
                              .uk_min = nan,
                              .uk_max = nan,
                              .pk_min = nan,
                              .pk_max = nan,
                              .r_grounding_from = 1.0,
                              .x_grounding_from = 4.0,
                              .r_grounding_to = 0,
                              .x_grounding_to = 0};
    TransformerInput T2_input{.id = 2,
                              .from_node = 0,
                              .to_node = 1,
                              .from_status = 1,
                              .to_status = 1,
                              .u1 = 69e3,
                              .u2 = u_t1,
                              .sn = 50e6,
                              .uk = uk_t2,
                              .pk = pk_t2,
                              .i0 = 0.0,
                              .p0 = 0.0,
                              .winding_from = WindingType::delta,
                              .winding_to = WindingType::wye_n,
                              .clock = 11, // reversed
                              .tap_side = BranchSide::from,
                              .tap_pos = 0,
                              .tap_min = 0,
                              .tap_max = 0,
                              .tap_nom = 0,
                              .tap_size = 0.0,
                              .uk_min = nan,
                              .uk_max = nan,
                              .pk_min = nan,
                              .pk_max = nan,
                              .r_grounding_from = 0,
                              .x_grounding_from = 0,
                              .r_grounding_to = 0,
                              .x_grounding_to = 0};
    TransformerInput T3_input{.id = 2,
                              .from_node = 0,
                              .to_node = 1,
                              .from_status = 1,
                              .to_status = 1,
                              .u1 = 13.8e3,
                              .u2 = u_t1,
                              .sn = 10e6,
                              .uk = uk_t3,
                              .pk = pk_t3,
                              .i0 = 0.0,
                              .p0 = 0.0,
                              .winding_from = WindingType::delta,
                              .winding_to = WindingType::wye_n,
                              .clock = 11, // reversed
                              .tap_side = BranchSide::from,
                              .tap_pos = 0,
                              .tap_min = 0,
                              .tap_max = 0,
                              .tap_nom = 0,
                              .tap_size = 0.0,
                              .uk_min = nan,
                              .uk_max = nan,
                              .pk_min = nan,
                              .pk_max = nan,
                              .r_grounding_from = 0,
                              .x_grounding_from = 0,
                              .r_grounding_to = 0,
                              .x_grounding_to = 0};

    auto make_trafos = [](TransformerInput T1, TransformerInput T2, TransformerInput T3) {
        Transformer const t1{T1, 138e3, 138e3};
        Transformer const t2{T2, 69e3, 138e3};
        Transformer const t3{T3, 13.8e3, 138e3};
        return std::array<Transformer, 3>{t1, t2, t3};
    };

    std::vector<std::array<Transformer, 3>> trafos_vec;
    // 0 YN d1 d1
    trafos_vec.emplace_back(make_trafos(T1_input, T2_input, T3_input));
    // 1 D YN1 YN1
    T2_input.winding_to = WindingType::delta;
    T3_input.winding_to = WindingType::delta;
    T2_input.winding_from = WindingType::wye_n;
    T3_input.winding_from = WindingType::wye_n;
    trafos_vec.emplace_back(make_trafos(T1_input, T2_input, T3_input));
    // 2 YN yn12 d1
    T2_input.winding_from = WindingType::wye_n;
    T3_input.winding_from = WindingType::delta;
    T2_input.winding_to = WindingType::wye_n;
    T3_input.winding_to = WindingType::wye_n;
    T2_input.clock = 12;
    T2_input.r_grounding_from = 2.0;
    T2_input.x_grounding_from = 6.0;
    trafos_vec.emplace_back(make_trafos(T1_input, T2_input, T3_input));
    // 3 Yn y12 d1
    T2_input.winding_from = WindingType::wye;
    trafos_vec.emplace_back(make_trafos(T1_input, T2_input, T3_input));
    // 4 tap max limit and side 2
    T1_input.u1 = 138e3;
    T1_input.u2 = 138e3;
    T2_input.u1 = 69e3 + 1 * 10 * 1380;
    T2_input.u2 = 138e3;
    T3_input.u2 = 138e3;
    trafos_vec.emplace_back(make_trafos(T1_input, T2_input, T3_input));
    // 5 tap min limit and side 3
    T2_input.u1 = 69e3;
    T3_input.u1 = 13.8e3 + 1 * (-8) * 1380;
    trafos_vec.emplace_back(make_trafos(T1_input, T2_input, T3_input));
    // 6 reverse tap
    T3_input.u1 = 13.8e3 + (-1) * 2 * 1380;
    trafos_vec.emplace_back(make_trafos(T1_input, T2_input, T3_input));
    // 7 uk,pk min and max
    // calculated manually
    T1_input.uk = 0.1575;
    T2_input.uk = -0.04375;
    T3_input.uk = 0.03625;
    T1_input.pk = 1040.4e3;
    T2_input.pk = -527.5e3;
    T3_input.pk = 116.1e3;
    trafos_vec.emplace_back(make_trafos(T1_input, T2_input, T3_input));

    // sym admittances of converted 3 2wdg transformers of 3wdg transformer vector
    for (size_t trafo = 0; trafo < trafos_vec.size(); ++trafo) {
        std::array<BranchCalcParam<symmetric_t>, 3> calc_params = vec[trafo].calc_param<symmetric_t>();
        std::array<BranchCalcParam<symmetric_t>, 3> test_params = vec[trafo].calc_param<symmetric_t>();
        for (size_t i = 0; i < 3; ++i) {
            calc_params[i] = trafos_vec[trafo][i].calc_param<symmetric_t>();
        }
        for (size_t i = 0; i < 3; ++i) {
            for (size_t value_no = 0; value_no < 3; ++value_no) {
                CHECK(cabs(calc_params[i].value[value_no] - test_params[i].value[value_no]) < numerical_tolerance);
            }
        }
    }
    for (size_t trafo = 0; trafo < trafos_vec.size(); ++trafo) {
        auto const actual_params = vec[trafo].calc_param<asymmetric_t>();
        ComplexTensor<asymmetric_t> const matrix = get_sym_matrix();
        ComplexTensor<asymmetric_t> const inverse = get_sym_matrix_inv();
        for (size_t i = 0; i != actual_params.size(); ++i) {
            auto const reference_params = trafos_vec[trafo][i].calc_param<asymmetric_t>();
            for (size_t value = 0; value != actual_params[i].value.size(); ++value) {
                auto const actual_012 = dot(inverse, actual_params[i].value[value], matrix);
                auto const reference_012 = dot(inverse, reference_params.value[value], matrix);
                CHECK(cabs(actual_012(1, 1) - reference_012(1, 1)) < numerical_tolerance);
                CHECK(cabs(actual_012(2, 2) - reference_012(2, 2)) < numerical_tolerance);
            }
        }
    }

    // Check phase shift
    std::array<double, 3> test_shift = vec[0].phase_shift();
    std::array<double, 3> shift = {0.0, -1 * deg_30, -1 * deg_30};
    for (size_t i = 0; i < 3; i++) {
        CHECK(test_shift[i] == shift[i]);
    }

    SUBCASE("Check output of branch 3") {
        // TODO asym output check
        // Branch initialization: s_f, s_t, i_f, i_t
        BranchSolverOutput<symmetric_t> const b1_output{
            .s_f = (1.0 - 2.0i), .s_t = (2.0 - 3.0i), .i_f = (1.5 - 2.5i), .i_t = (2.5 - 3.5i)};
        BranchSolverOutput<symmetric_t> const b2_output{
            .s_f = (2.0 - 3.0i), .s_t = (-3.0 + 2.0i), .i_f = (1.5 - 2.5i), .i_t = (-4.0 + 1.5i)};
        BranchSolverOutput<symmetric_t> const b3_output{
            .s_f = (3.0 + 1.0i), .s_t = (1.0 + 1.0i), .i_f = (1.5 - 2.5i), .i_t = (1.5 + 2.0i)};

        Branch3Output<symmetric_t> const sym_output = vec[0].get_output(b1_output, b2_output, b3_output);

        double const out_p_1 = base_power<symmetric_t> * 1;
        double const out_q_1 = base_power<symmetric_t> * (-2);
        double const out_i_1 = base_i_1 * cabs(b1_output.i_f);
        double const out_s_1 = base_power<symmetric_t> * cabs(b1_output.s_f);

        double const out_p_2 = base_power<symmetric_t> * 2;
        double const out_q_2 = base_power<symmetric_t> * (-3);
        double const out_i_2 = base_i_2 * cabs(b2_output.i_f);
        double const out_s_2 = base_power<symmetric_t> * cabs(b2_output.s_f);

        double const out_p_3 = base_power<symmetric_t> * 3;
        double const out_q_3 = base_power<symmetric_t> * 1;
        double const out_i_3 = base_i_3 * cabs(b3_output.i_f);
        double const out_s_3 = base_power<symmetric_t> * cabs(b3_output.s_f);
        double const out_loading_1 = 0.037267800;
        double const out_loading_2 = 0.072111026;
        double const out_loading_3 = 0.316227766;

        CHECK(sym_output.id == 1);
        CHECK(sym_output.energized);
        CHECK(sym_output.p_1 == doctest::Approx(out_p_1));
        CHECK(sym_output.q_1 == doctest::Approx(out_q_1));
        CHECK(sym_output.i_1 == doctest::Approx(out_i_1));
        CHECK(sym_output.s_1 == doctest::Approx(out_s_1));
        CHECK(sym_output.p_2 == doctest::Approx(out_p_2));
        CHECK(sym_output.q_2 == doctest::Approx(out_q_2));
        CHECK(sym_output.i_2 == doctest::Approx(out_i_2));
        CHECK(sym_output.s_2 == doctest::Approx(out_s_2));
        CHECK(sym_output.p_3 == doctest::Approx(out_p_3));
        CHECK(sym_output.q_3 == doctest::Approx(out_q_3));
        CHECK(sym_output.i_3 == doctest::Approx(out_i_3));
        CHECK(sym_output.s_3 == doctest::Approx(out_s_3));
        CHECK(sym_output.loading_1 == doctest::Approx(out_loading_1));
        CHECK(sym_output.loading_2 == doctest::Approx(out_loading_2));
        CHECK(sym_output.loading_3 == doctest::Approx(out_loading_3));
        // max loading is at branch 3
        CHECK(sym_output.loading == doctest::Approx(out_loading_3));

        BranchSolverOutput<asymmetric_t> const asym_b1_output{.s_f = {(1.0 - 2.0i), (1.0 - 2.0i), (1.0 - 2.0i)},
                                                              .s_t = {(2.0 - 3.0i), (2.0 - 3.0i), (2.0 - 3.0i)},
                                                              .i_f = {(1.5 - 2.5i), (1.5 - 2.5i), (1.5 - 2.5i)},
                                                              .i_t = {(2.5 - 3.5i), (2.5 - 3.5i), (2.5 - 3.5i)}};
        BranchSolverOutput<asymmetric_t> const asym_b2_output{.s_f = {(2.0 - 3.0i), (2.0 - 3.0i), (2.0 - 3.0i)},
                                                              .s_t = {(-3.0 + 2.0i), (-3.0 + 2.0i), (-3.0 + 2.0i)},
                                                              .i_f = {(1.5 - 2.5i), (1.5 - 2.5i), (1.5 - 2.5i)},
                                                              .i_t = {(-4.0 + 1.5i), (-4.0 + 1.5i), (-4.0 + 1.5i)}};
        BranchSolverOutput<asymmetric_t> const asym_b3_output{.s_f = {(3.0 + 1.0i), (3.0 + 1.0i), (3.0 + 1.0i)},
                                                              .s_t = {(1.0 + 1.0i), (1.0 + 1.0i), (1.0 + 1.0i)},
                                                              .i_f = {(1.5 - 2.5i), (1.5 - 2.5i), (1.5 - 2.5i)},
                                                              .i_t = {(1.5 + 2.0i), (1.5 + 2.0i), (1.5 + 2.0i)}};

        Branch3Output<asymmetric_t> asym_output = vec[0].get_output(asym_b1_output, asym_b2_output, asym_b3_output);

        CHECK(asym_output.id == 1);
        CHECK(asym_output.energized);
        CHECK(asym_output.p_1(0) == doctest::Approx(out_p_1 / 3));
        CHECK(asym_output.q_1(1) == doctest::Approx(out_q_1 / 3));
        CHECK(asym_output.i_1(2) == doctest::Approx(out_i_1));
        CHECK(asym_output.s_1(0) == doctest::Approx(out_s_1 / 3));
        CHECK(asym_output.p_2(1) == doctest::Approx(out_p_2 / 3));
        CHECK(asym_output.q_2(2) == doctest::Approx(out_q_2 / 3));
        CHECK(asym_output.i_2(0) == doctest::Approx(out_i_2));
        CHECK(asym_output.s_2(1) == doctest::Approx(out_s_2 / 3));
        CHECK(asym_output.p_3(2) == doctest::Approx(out_p_3 / 3));
        CHECK(asym_output.q_3(0) == doctest::Approx(out_q_3 / 3));
        CHECK(asym_output.i_3(1) == doctest::Approx(out_i_3));
        CHECK(asym_output.s_3(2) == doctest::Approx(out_s_3 / 3));
        CHECK(asym_output.loading_1 == doctest::Approx(out_loading_1));
        CHECK(asym_output.loading_2 == doctest::Approx(out_loading_2));
        CHECK(asym_output.loading_3 == doctest::Approx(out_loading_3));
        // max loading is at branch 3
        CHECK(asym_output.loading == doctest::Approx(out_loading_3));
    }

    SUBCASE("Check asym short circuit output of branch 3") {
        ComplexValue<symmetric_t> const i_1{1.5 - 2.5i};
        ComplexValue<symmetric_t> const i_2{1.0 - 2.2i};
        ComplexValue<symmetric_t> const i_3{1.3 - 2.1i};
        ComplexValue<asymmetric_t> const i_1_asym{1.5 - 2.5i};
        ComplexValue<asymmetric_t> const i_2_asym{1.0 - 2.2i};
        ComplexValue<asymmetric_t> const i_3_asym{1.3 - 2.1i};

        Branch3ShortCircuitOutput asym_sc_output = vec[0].get_sc_output(i_1_asym, i_2_asym, i_3_asym);

        CHECK(asym_sc_output.id == 1);
        CHECK(asym_sc_output.energized == 1);
        CHECK(asym_sc_output.i_1(2) == doctest::Approx(cabs(i_1) * base_i_1));
        CHECK(asym_sc_output.i_2(0) == doctest::Approx(cabs(i_2) * base_i_2));
        CHECK(asym_sc_output.i_3(1) == doctest::Approx(cabs(i_3) * base_i_3));
        CHECK(asym_sc_output.i_1_angle(2) == doctest::Approx(arg(i_1) + deg_120));
        CHECK(asym_sc_output.i_2_angle(0) == doctest::Approx(arg(i_2)));
        CHECK(asym_sc_output.i_3_angle(1) == doctest::Approx(arg(i_3) - deg_120));
    }

    SUBCASE("Check sym short circuit output of branch 3") {
        ComplexValue<symmetric_t> const i_1{1.5 - 2.5i};
        ComplexValue<symmetric_t> const i_2{1.0 - 2.2i};
        ComplexValue<symmetric_t> const i_3{1.3 - 2.1i};

        BranchShortCircuitSolverOutput<symmetric_t> const sym_b1_output{.i_f = i_1, .i_t = ComplexValue<symmetric_t>{}};
        BranchShortCircuitSolverOutput<symmetric_t> const sym_b2_output{.i_f = i_2, .i_t = ComplexValue<symmetric_t>{}};
        BranchShortCircuitSolverOutput<symmetric_t> const sym_b3_output{.i_f = i_3, .i_t = ComplexValue<symmetric_t>{}};

        Branch3ShortCircuitOutput sym_sc_output = vec[0].get_sc_output(sym_b1_output, sym_b2_output, sym_b3_output);

        ComplexValue<asymmetric_t> const i_1_asym{1.5 - 2.5i};
        ComplexValue<asymmetric_t> const i_2_asym{1.0 - 2.2i};
        ComplexValue<asymmetric_t> const i_3_asym{1.3 - 2.1i};

        BranchShortCircuitSolverOutput<asymmetric_t> const asym_b1_output{.i_f = i_1_asym,
                                                                          .i_t = ComplexValue<asymmetric_t>{}};
        BranchShortCircuitSolverOutput<asymmetric_t> const asym_b2_output{.i_f = i_2_asym,
                                                                          .i_t = ComplexValue<asymmetric_t>{}};
        BranchShortCircuitSolverOutput<asymmetric_t> const asym_b3_output{.i_f = i_3_asym,
                                                                          .i_t = ComplexValue<asymmetric_t>{}};

        Branch3ShortCircuitOutput asym_sc_output = vec[0].get_sc_output(asym_b1_output, asym_b2_output, asym_b3_output);

        CHECK(sym_sc_output.id == asym_sc_output.id);
        CHECK(sym_sc_output.energized == asym_sc_output.energized);
        CHECK(sym_sc_output.i_1(2) == doctest::Approx(asym_sc_output.i_1(2)));
        CHECK(sym_sc_output.i_2(0) == doctest::Approx(asym_sc_output.i_2(0)));
        CHECK(sym_sc_output.i_3(1) == doctest::Approx(asym_sc_output.i_3(1)));
        CHECK(sym_sc_output.i_1_angle(2) == doctest::Approx(asym_sc_output.i_1_angle(2)));
        CHECK(sym_sc_output.i_2_angle(0) == doctest::Approx(asym_sc_output.i_2_angle(0)));
        CHECK(sym_sc_output.i_3_angle(1) == doctest::Approx(asym_sc_output.i_3_angle(1)));
    }

    SUBCASE("No source results") {
        Branch3Output<asymmetric_t> output = vec[0].get_null_output<asymmetric_t>();
        CHECK(output.id == 1);
        CHECK(!output.energized);
        CHECK(output.p_1(0) == 0);
        CHECK(output.q_1(1) == 0);
        CHECK(output.i_1(2) == 0);
        CHECK(output.s_1(0) == 0);
        CHECK(output.p_2(1) == 0);
        CHECK(output.q_2(2) == 0);
        CHECK(output.i_2(0) == 0);
        CHECK(output.s_2(1) == 0);
        CHECK(output.p_3(2) == 0);
        CHECK(output.q_3(0) == 0);
        CHECK(output.i_3(1) == 0);
        CHECK(output.s_3(2) == 0);
        CHECK(output.loading == 0);
    }

    SUBCASE("No source short circuit results") {
        Branch3ShortCircuitOutput output = vec[0].get_null_sc_output();
        CHECK(output.id == 1);
        CHECK(!output.energized);
        CHECK(output.i_1(2) == 0);
        CHECK(output.i_2(0) == 0);
        CHECK(output.i_3(1) == 0);
        CHECK(output.i_1_angle(2) == 0);
        CHECK(output.i_2_angle(0) == 0);
        CHECK(output.i_3_angle(1) == 0);
    }

    SUBCASE("Branch3 partially into itself") {
        input.node_2 = 2;
        CHECK_NOTHROW(ThreeWindingTransformer(input, 138e3, 69e3, 13.8e3));
        input.node_2 = 3;
    }

    SUBCASE("Branch3 fully into itself") {
        input.node_2 = 2;
        input.node_3 = 2;
        CHECK_NOTHROW(ThreeWindingTransformer(input, 138e3, 69e3, 13.8e3));
        input.node_2 = 3;
        input.node_3 = 4;
    }

    SUBCASE("Periodic clock input") {
        input.clock_12 = 24;
        input.clock_13 = 37;
        ThreeWindingTransformer const trafo_24_36(input, 138e3, 69e3, 13.8e3);
        CHECK(trafo_24_36.clock_12() == 0);
        CHECK(trafo_24_36.clock_13() == 1);

        input.clock_12 = -2;
        input.clock_13 = -13;
        ThreeWindingTransformer const trafo_m2_m13(input, 138e3, 69e3, 13.8e3);
        CHECK(trafo_m2_m13.clock_12() == 10);
        CHECK(trafo_m2_m13.clock_13() == 11);

        input.winding_2 = WindingType::delta;
        input.winding_3 = WindingType::delta;
        input.clock_12 = 25;
        input.clock_13 = 13;
        ThreeWindingTransformer const trafo_25_13(input, 138e3, 69e3, 13.8e3);
        CHECK(trafo_25_13.clock_12() == 1);
        CHECK(trafo_25_13.clock_13() == 1);
    }

    SUBCASE("Test i base") {
        CHECK(vec[0].base_i_1() == doctest::Approx(base_i_1));
        CHECK(vec[0].base_i_2() == doctest::Approx(base_i_2));
        CHECK(vec[0].base_i_3() == doctest::Approx(base_i_3));
    }

    SUBCASE("update - check changed") {
        SUBCASE("update tap") {
            auto changed = vec[0].update(ThreeWindingTransformerUpdate{
                .id = 1, .status_1 = na_IntS, .status_2 = na_IntS, .status_3 = na_IntS, .tap_pos = -2});
            CHECK(!changed.topo);
            CHECK(changed.param);
        }
        SUBCASE("update status_1") {
            auto changed = vec[0].update(ThreeWindingTransformerUpdate{
                .id = 1, .status_1 = 0, .status_2 = 1, .status_3 = 1, .tap_pos = na_IntS});
            CHECK(changed.topo);
            CHECK(changed.param);
        }
        SUBCASE("update status_2") {
            auto changed = vec[0].update(ThreeWindingTransformerUpdate{
                .id = 1, .status_1 = 1, .status_2 = 0, .status_3 = 1, .tap_pos = na_IntS});
            CHECK(changed.topo);
            CHECK(changed.param);
        }
        SUBCASE("update status_3") {
            auto changed = vec[0].update(ThreeWindingTransformerUpdate{
                .id = 1, .status_1 = 1, .status_2 = 1, .status_3 = 0, .tap_pos = na_IntS});
            CHECK(changed.topo);
            CHECK(changed.param);
        }
        SUBCASE("update status") {
            auto changed = vec[0].update(ThreeWindingTransformerUpdate{
                .id = 1, .status_1 = 0, .status_2 = 0, .status_3 = 0, .tap_pos = na_IntS});
            CHECK(changed.topo);
            CHECK(changed.param);
        }
        SUBCASE("update status & tap") {
            auto changed = vec[0].update(
                ThreeWindingTransformerUpdate{.id = 1, .status_1 = 0, .status_2 = 0, .status_3 = 0, .tap_pos = -2});
            CHECK(changed.topo);
            CHECK(changed.param);
        }
        SUBCASE("update none") {
            auto changed = vec[0].update(ThreeWindingTransformerUpdate{
                .id = 1, .status_1 = na_IntS, .status_2 = na_IntS, .status_3 = na_IntS, .tap_pos = na_IntS});
            CHECK(!changed.topo);
            CHECK(!changed.param);
        }
    }

    SUBCASE("Update inverse") {
        ThreeWindingTransformerUpdate three_winding_transformer_update{
            .id = 1, .status_1 = na_IntS, .status_2 = na_IntS, .status_3 = na_IntS, .tap_pos = na_IntS};
        auto expected = three_winding_transformer_update;

        auto const& transformer = vec.front();

        SUBCASE("Identical") {
            // default values
        }

        SUBCASE("status_1") {
            SUBCASE("same") { three_winding_transformer_update.status_1 = status_to_int(transformer.status_1()); }
            SUBCASE("different") { three_winding_transformer_update.status_1 = IntS{0}; }
            expected.status_1 = status_to_int(transformer.status_1());
        }

        SUBCASE("status_2") {
            SUBCASE("same") { three_winding_transformer_update.status_2 = status_to_int(transformer.status_2()); }
            SUBCASE("different") { three_winding_transformer_update.status_2 = IntS{0}; }
            expected.status_2 = status_to_int(transformer.status_2());
        }

        SUBCASE("status_3") {
            SUBCASE("same") { three_winding_transformer_update.status_3 = status_to_int(transformer.status_3()); }
            SUBCASE("different") { three_winding_transformer_update.status_3 = IntS{0}; }
            expected.status_3 = status_to_int(transformer.status_3());
        }

        SUBCASE("Tap pos") {
            SUBCASE("same") { three_winding_transformer_update.tap_pos = IntS{0}; }
            SUBCASE("different") { three_winding_transformer_update.tap_pos = IntS{0}; }
            expected.tap_pos = IntS{2};
        }

        SUBCASE("multiple") {
            three_winding_transformer_update.status_1 = IntS{0};
            three_winding_transformer_update.status_2 = IntS{0};
            three_winding_transformer_update.status_3 = IntS{0};
            three_winding_transformer_update.tap_pos = IntS{0};
            expected.status_1 = status_to_int(transformer.status_1());
            expected.status_2 = status_to_int(transformer.status_2());
            expected.status_3 = status_to_int(transformer.status_3());
            expected.tap_pos = IntS{2};
        }

        auto const inv = transformer.inverse(three_winding_transformer_update);

        CHECK(inv.id == expected.id);
        CHECK(inv.status_1 == expected.status_1);
        CHECK(inv.status_2 == expected.status_2);
        CHECK(inv.status_3 == expected.status_3);
        CHECK(inv.tap_pos == expected.tap_pos);
    }
    SUBCASE("Test optional tap pos/nom") {
        input.tap_nom = 1;
        input.tap_pos = na_IntS;
        std::vector<ThreeWindingTransformer> trafo_vec;
        trafo_vec.emplace_back(input, 138e3, 69e3, 13.8e3);
        input.tap_nom = na_IntS;
        trafo_vec.emplace_back(input, 138e3, 69e3, 13.8e3);
        CHECK(trafo_vec[0].tap_pos() == 1);
        CHECK(trafo_vec[1].tap_pos() == 0);
        CHECK(trafo_vec[1].tap_nom() == 0);
    }
}

namespace {

ThreeWindingTransformerInput make_zero_sequence_input() {
    return {.id = 1,
            .node_1 = 2,
            .node_2 = 3,
            .node_3 = 4,
            .status_1 = 1,
            .status_2 = 1,
            .status_3 = 1,
            .u1 = 110e3,
            .u2 = 33e3,
            .u3 = 11e3,
            .sn_1 = 100e6,
            .sn_2 = 80e6,
            .sn_3 = 30e6,
            .uk_12 = 0.12,
            .uk_13 = 0.09,
            .uk_23 = 0.07,
            .pk_12 = 400e3,
            .pk_13 = 250e3,
            .pk_23 = 180e3,
            .i0 = 0.008,
            .p0 = 40e3,
            .i0_zero_sequence = 0.03,
            .p0_zero_sequence = 20e3,
            .winding_1 = WindingType::wye,
            .winding_2 = WindingType::wye_n,
            .winding_3 = WindingType::delta,
            .clock_12 = 0,
            .clock_13 = 1,
            .tap_side = Branch3Side::side_1,
            .tap_pos = 0,
            .tap_min = -8,
            .tap_max = 8,
            .tap_nom = 0,
            .tap_size = 550.0,
            .uk_12_min = nan,
            .uk_12_max = nan,
            .uk_13_min = nan,
            .uk_13_max = nan,
            .uk_23_min = nan,
            .uk_23_max = nan,
            .pk_12_min = nan,
            .pk_12_max = nan,
            .pk_13_min = nan,
            .pk_13_max = nan,
            .pk_23_min = nan,
            .pk_23_max = nan,
            .r_grounding_1 = 0.5,
            .x_grounding_1 = 1.5,
            .r_grounding_2 = 0.2,
            .x_grounding_2 = 0.8,
            .r_grounding_3 = 0.1,
            .x_grounding_3 = 0.3};
}

double expected_adjusted_tap_value(double tap_pos, double tap_min, double tap_max, double tap_nom, double value,
                                   double value_min, double value_max) {
    if (is_nan(value_min)) {
        value_min = value;
    }
    if (is_nan(value_max)) {
        value_max = value;
    }
    if (tap_pos >= std::min(tap_nom, tap_max) && tap_pos <= std::max(tap_nom, tap_max)) {
        return tap_max == tap_nom ? value : value + (tap_pos - tap_nom) * (value_max - value) / (tap_max - tap_nom);
    }
    return tap_min == tap_nom ? value : value + (tap_pos - tap_nom) * (value_min - value) / (tap_min - tap_nom);
}

struct ExpectedZeroSequence {
    std::array<BranchCalcParam<symmetric_t>, 3> arm;
    DoubleComplex core;
};

ExpectedZeroSequence independently_expected_zero_sequence(ThreeWindingTransformerInput const& input,
                                                          std::array<double, 3> rated_voltage) {
    std::array<double, 3> voltage{input.u1, input.u2, input.u3};
    std::array<double, 3> const sn{input.sn_1, input.sn_2, input.sn_3};
    double const tap_direction = input.tap_max > input.tap_min ? 1.0 : -1.0;
    voltage[static_cast<size_t>(input.tap_side)] += tap_direction * (input.tap_pos - input.tap_nom) * input.tap_size;

    std::array<double, 3> pair_uk = {
        expected_adjusted_tap_value(input.tap_pos, input.tap_min, input.tap_max, input.tap_nom, input.uk_12,
                                    input.uk_12_min, input.uk_12_max),
        expected_adjusted_tap_value(input.tap_pos, input.tap_min, input.tap_max, input.tap_nom, input.uk_13,
                                    input.uk_13_min, input.uk_13_max),
        expected_adjusted_tap_value(input.tap_pos, input.tap_min, input.tap_max, input.tap_nom, input.uk_23,
                                    input.uk_23_min, input.uk_23_max),
    };
    std::array<double, 3> pair_pk = {
        expected_adjusted_tap_value(input.tap_pos, input.tap_min, input.tap_max, input.tap_nom, input.pk_12,
                                    input.pk_12_min, input.pk_12_max),
        expected_adjusted_tap_value(input.tap_pos, input.tap_min, input.tap_max, input.tap_nom, input.pk_13,
                                    input.pk_13_min, input.pk_13_max),
        expected_adjusted_tap_value(input.tap_pos, input.tap_min, input.tap_max, input.tap_nom, input.pk_23,
                                    input.pk_23_min, input.pk_23_max),
    };

    std::array<std::pair<size_t, size_t>, 3> const side_pairs{{{0, 1}, {0, 2}, {1, 2}}};
    for (size_t i = 0; i != pair_uk.size(); ++i) {
        auto const [side_a, side_b] = side_pairs[i];
        double const ratio = sn[0] / std::min(sn[side_a], sn[side_b]);
        pair_uk[i] *= ratio;
        pair_pk[i] *= ratio * ratio;
    }

    std::array<double, 3> uk{
        0.5 * (pair_uk[0] + pair_uk[1] - pair_uk[2]),
        0.5 * (pair_uk[0] + pair_uk[2] - pair_uk[1]) * sn[1] / sn[0],
        0.5 * (pair_uk[1] + pair_uk[2] - pair_uk[0]) * sn[2] / sn[0],
    };
    std::array<double, 3> pk{
        0.5 * (pair_pk[0] + pair_pk[1] - pair_pk[2]),
        0.5 * (pair_pk[0] + pair_pk[2] - pair_pk[1]) * sn[1] * sn[1] / sn[0] / sn[0],
        0.5 * (pair_pk[1] + pair_pk[2] - pair_pk[0]) * sn[2] * sn[2] / sn[0] / sn[0],
    };

    double const core_abs = input.i0_zero_sequence * sn[0] / base_power_3p;
    double const core_real = input.p0_zero_sequence / base_power_3p;
    double const core_imag_squared = core_abs * core_abs - core_real * core_real;
    DoubleComplex const core{core_real, core_imag_squared > 0.0 ? -std::sqrt(core_imag_squared) : 0.0};

    std::array<WindingType, 3> const winding{input.winding_1, input.winding_2, input.winding_3};
    std::array<bool, 3> const connected{input.status_1 != 0, input.status_2 != 0, input.status_3 != 0};
    std::array<IntS, 3> const clock{0, input.clock_12, input.clock_13};
    auto const* const anchor = std::ranges::find(winding, WindingType::wye_n);
    std::array<double, 3> polarity{1.0, 1.0, 1.0};
    if (anchor != winding.end()) {
        auto const anchor_clock = clock[static_cast<size_t>(anchor - winding.begin())];
        for (size_t i = 0; i != winding.size(); ++i) {
            if (winding[i] == WindingType::wye_n) {
                IntS const relative = map_to_cyclic_range(static_cast<IntS>(clock[i] - anchor_clock), IntS{12});
                polarity[i] = relative % 4 == 0 ? 1.0 : -1.0;
            }
        }
    }

    std::array<DoubleComplex, 3> const grounding_ohm{
        DoubleComplex{is_nan(input.r_grounding_1) ? 0.0 : input.r_grounding_1,
                      is_nan(input.x_grounding_1) ? 0.0 : input.x_grounding_1},
        DoubleComplex{is_nan(input.r_grounding_2) ? 0.0 : input.r_grounding_2,
                      is_nan(input.x_grounding_2) ? 0.0 : input.x_grounding_2},
        DoubleComplex{is_nan(input.r_grounding_3) ? 0.0 : input.r_grounding_3,
                      is_nan(input.x_grounding_3) ? 0.0 : input.x_grounding_3},
    };

    ExpectedZeroSequence result{.arm = {}, .core = core};
    bool const has_delta = std::ranges::find(winding, WindingType::delta) != winding.end();
    for (size_t i = 0; i != result.arm.size(); ++i) {
        double const z_abs = cabs(uk[i]) * voltage[0] * voltage[0] / sn[i];
        double const z_real = pk[i] * voltage[0] * voltage[0] / sn[i] / sn[i];
        double const z_imag_squared = z_abs * z_abs - z_real * z_real;
        double const sign = uk[i] >= 0.0 ? 1.0 : -1.0;
        DoubleComplex const z_series =
            DoubleComplex{z_real, sign * (z_imag_squared > 0.0 ? std::sqrt(z_imag_squared) : 0.0)} * base_power_3p /
            rated_voltage[0] / rated_voltage[0];
        double const k = voltage[i] / voltage[0] * rated_voltage[0] / rated_voltage[i];
        DoubleComplex const z_grounding =
            grounding_ohm[i] * base_power_3p / rated_voltage[i] / rated_voltage[i] / k / k;

        switch (winding[i]) {
        case WindingType::wye_n:
            if (connected[i]) {
                DoubleComplex const y = 1.0 / (z_series + 3.0 * z_grounding);
                DoubleComplex const tau = k * polarity[i];
                result.arm[i].yff() = y / k / k;
                result.arm[i].yft() = -y / conj(tau);
                result.arm[i].ytf() = -y / tau;
                result.arm[i].ytt() = y;
            }
            break;
        case WindingType::delta:
            result.arm[i].ytt() = 1.0 / z_series;
            break;
        case WindingType::zigzag_n:
            if (connected[i]) {
                result.arm[i].yff() = (1.0 / (0.1 * z_series + 3.0 * z_grounding)) / k / k;
            }
            break;
        case WindingType::wye:
        case WindingType::zigzag:
            break;
        default:
            FAIL("Unexpected winding type");
        }

        bool const floating = winding[i] == WindingType::wye || winding[i] == WindingType::zigzag ||
                              winding[i] == WindingType::delta ||
                              (winding[i] == WindingType::wye_n && cabs(core) == 0.0 && !has_delta);
        if (connected[i] && floating && uk[i] != 0.0) {
            result.arm[i].yff() +=
                DoubleComplex{0.0, -transformer_low_susceptance_ratio * sn[i] / base_power_3p / cabs(uk[i])};
        }
    }
    return result;
}

void check_zero_sequence(ThreeWindingTransformerInput const& input, std::array<double, 3> rated_voltage) {
    ThreeWindingTransformer const transformer{input, rated_voltage[0], rated_voltage[1], rated_voltage[2]};
    auto const actual = transformer.calc_param<asymmetric_t>();
    ExpectedZeroSequence const expected = independently_expected_zero_sequence(input, rated_voltage);
    ComplexTensor<asymmetric_t> const matrix = get_sym_matrix();
    ComplexTensor<asymmetric_t> const inverse = get_sym_matrix_inv();

    bool const any_connected = input.status_1 != 0 || input.status_2 != 0 || input.status_3 != 0;
    if (!any_connected) {
        for (auto const& arm : actual) {
            for (auto const& value : arm.value) {
                CHECK((cabs(value) < numerical_tolerance).all());
            }
        }
        CHECK((cabs(transformer.calc_core_param<asymmetric_t>()) < numerical_tolerance).all());
        return;
    }
    for (size_t arm = 0; arm != actual.size(); ++arm) {
        for (size_t value = 0; value != actual[arm].value.size(); ++value) {
            ComplexTensor<asymmetric_t> const y012 = dot(inverse, actual[arm].value[value], matrix);
            CHECK(cabs(y012(0, 0) - expected.arm[arm].value[value]) < numerical_tolerance);
            CHECK(cabs(y012(0, 1)) < numerical_tolerance);
            CHECK(cabs(y012(0, 2)) < numerical_tolerance);
            CHECK(cabs(y012(1, 0)) < numerical_tolerance);
            CHECK(cabs(y012(2, 0)) < numerical_tolerance);
        }
    }
    ComplexTensor<asymmetric_t> const core012 = dot(inverse, transformer.calc_core_param<asymmetric_t>(), matrix);
    CHECK(cabs(core012(0, 0) - expected.core) < numerical_tolerance);
    CHECK(cabs(core012(1, 1)) < numerical_tolerance);
    CHECK(cabs(core012(2, 2)) < numerical_tolerance);
}

constexpr bool is_wye(WindingType winding) { return winding == WindingType::wye || winding == WindingType::wye_n; }

IntS clock_for(WindingType from, WindingType to) { return is_wye(from) == is_wye(to) ? IntS{0} : IntS{1}; }

ThreeWindingTransformerInput permute_input(ThreeWindingTransformerInput input, std::array<size_t, 3> order) {
    auto const pair = [](std::array<std::array<double, 3>, 3> values, size_t a, size_t b) {
        return values[std::min(a, b)][std::max(a, b)];
    };

    std::array<double, 3> const u{input.u1, input.u2, input.u3};
    std::array<double, 3> const sn{input.sn_1, input.sn_2, input.sn_3};
    std::array<IntS, 3> const status{input.status_1, input.status_2, input.status_3};
    std::array<WindingType, 3> const winding{input.winding_1, input.winding_2, input.winding_3};
    std::array<IntS, 3> const clock{0, input.clock_12, input.clock_13};
    std::array<double, 3> const r_ground{input.r_grounding_1, input.r_grounding_2, input.r_grounding_3};
    std::array<double, 3> const x_ground{input.x_grounding_1, input.x_grounding_2, input.x_grounding_3};

    auto pair_matrix = [](double a12, double a13, double a23) {
        std::array<std::array<double, 3>, 3> result{};
        result[0][1] = result[1][0] = a12;
        result[0][2] = result[2][0] = a13;
        result[1][2] = result[2][1] = a23;
        return result;
    };

    input.u1 = u[order[0]];
    input.u2 = u[order[1]];
    input.u3 = u[order[2]];
    input.sn_1 = sn[order[0]];
    input.sn_2 = sn[order[1]];
    input.sn_3 = sn[order[2]];
    input.i0 *= sn[0] / sn[order[0]];
    input.i0_zero_sequence *= sn[0] / sn[order[0]];
    input.status_1 = status[order[0]];
    input.status_2 = status[order[1]];
    input.status_3 = status[order[2]];
    input.winding_1 = winding[order[0]];
    input.winding_2 = winding[order[1]];
    input.winding_3 = winding[order[2]];
    input.clock_12 = map_to_cyclic_range(static_cast<IntS>(clock[order[1]] - clock[order[0]]), IntS{12});
    input.clock_13 = map_to_cyclic_range(static_cast<IntS>(clock[order[2]] - clock[order[0]]), IntS{12});
    input.r_grounding_1 = r_ground[order[0]];
    input.r_grounding_2 = r_ground[order[1]];
    input.r_grounding_3 = r_ground[order[2]];
    input.x_grounding_1 = x_ground[order[0]];
    input.x_grounding_2 = x_ground[order[1]];
    input.x_grounding_3 = x_ground[order[2]];

    auto uk = pair_matrix(input.uk_12, input.uk_13, input.uk_23);
    auto uk_min = pair_matrix(input.uk_12_min, input.uk_13_min, input.uk_23_min);
    auto uk_max = pair_matrix(input.uk_12_max, input.uk_13_max, input.uk_23_max);
    auto pk = pair_matrix(input.pk_12, input.pk_13, input.pk_23);
    auto pk_min = pair_matrix(input.pk_12_min, input.pk_13_min, input.pk_23_min);
    auto pk_max = pair_matrix(input.pk_12_max, input.pk_13_max, input.pk_23_max);
    input.uk_12 = pair(uk, order[0], order[1]);
    input.uk_13 = pair(uk, order[0], order[2]);
    input.uk_23 = pair(uk, order[1], order[2]);
    input.uk_12_min = pair(uk_min, order[0], order[1]);
    input.uk_13_min = pair(uk_min, order[0], order[2]);
    input.uk_23_min = pair(uk_min, order[1], order[2]);
    input.uk_12_max = pair(uk_max, order[0], order[1]);
    input.uk_13_max = pair(uk_max, order[0], order[2]);
    input.uk_23_max = pair(uk_max, order[1], order[2]);
    input.pk_12 = pair(pk, order[0], order[1]);
    input.pk_13 = pair(pk, order[0], order[2]);
    input.pk_23 = pair(pk, order[1], order[2]);
    input.pk_12_min = pair(pk_min, order[0], order[1]);
    input.pk_13_min = pair(pk_min, order[0], order[2]);
    input.pk_23_min = pair(pk_min, order[1], order[2]);
    input.pk_12_max = pair(pk_max, order[0], order[1]);
    input.pk_13_max = pair(pk_max, order[0], order[2]);
    input.pk_23_max = pair(pk_max, order[1], order[2]);

    auto const old_tap_side = static_cast<size_t>(input.tap_side);
    for (size_t side = 0; side != order.size(); ++side) {
        if (order[side] == old_tap_side) {
            input.tap_side = static_cast<Branch3Side>(side);
            break;
        }
    }
    return input;
}

} // namespace

TEST_CASE("Three winding transformer zero sequence winding model") {
    std::array<double, 3> const rated{110e3, 33e3, 11e3};
    std::array<WindingType, 5> const winding_types{WindingType::wye, WindingType::wye_n, WindingType::delta,
                                                   WindingType::zigzag, WindingType::zigzag_n};

    SUBCASE("Independent matrix for all winding combinations") {
        for (WindingType const winding_1 : winding_types) {
            for (WindingType const winding_2 : winding_types) {
                for (WindingType const winding_3 : winding_types) {
                    auto input = make_zero_sequence_input();
                    input.winding_1 = winding_1;
                    input.winding_2 = winding_2;
                    input.winding_3 = winding_3;
                    input.clock_12 = clock_for(winding_1, winding_2);
                    input.clock_13 = clock_for(winding_1, winding_3);
                    CHECK_NOTHROW(check_zero_sequence(input, rated));
                }
            }
        }
    }

    SUBCASE("Required named configurations and zero-sequence polarity") {
        std::array<std::array<WindingType, 3>, 3> const configurations{{
            {WindingType::wye, WindingType::wye_n, WindingType::delta},
            {WindingType::wye_n, WindingType::wye_n, WindingType::delta},
            {WindingType::delta, WindingType::wye, WindingType::wye_n},
        }};
        for (auto const& winding : configurations) {
            auto input = make_zero_sequence_input();
            input.winding_1 = winding[0];
            input.winding_2 = winding[1];
            input.winding_3 = winding[2];
            input.clock_12 = clock_for(winding[0], winding[1]);
            input.clock_13 = clock_for(winding[0], winding[2]);
            check_zero_sequence(input, rated);
        }

        for (IntS const clock : std::array<IntS, 4>{0, 2, 6, 10}) {
            auto input = make_zero_sequence_input();
            input.winding_1 = WindingType::wye_n;
            input.winding_2 = WindingType::wye_n;
            input.winding_3 = WindingType::wye_n;
            input.clock_12 = clock;
            input.clock_13 = map_to_cyclic_range(static_cast<IntS>(clock + 2), IntS{12});
            check_zero_sequence(input, rated);
        }
    }

    SUBCASE("Every individual terminal status") {
        auto input = make_zero_sequence_input();
        input.winding_1 = WindingType::wye_n;
        input.winding_2 = WindingType::wye_n;
        input.winding_3 = WindingType::delta;
        for (size_t status_mask = 0; status_mask != 8U; ++status_mask) {
            input.status_1 = static_cast<IntS>((status_mask & 1U) != 0);
            input.status_2 = static_cast<IntS>((status_mask & 2U) != 0);
            input.status_3 = static_cast<IntS>((status_mask & 4U) != 0);
            check_zero_sequence(input, rated);
        }
    }

    SUBCASE("Tap on every side") {
        for (Branch3Side const side : std::array{Branch3Side::side_1, Branch3Side::side_2, Branch3Side::side_3}) {
            auto input = make_zero_sequence_input();
            input.tap_side = side;
            input.tap_pos = side == Branch3Side::side_2 ? -4 : 5;
            check_zero_sequence(input, rated);
        }
    }

    SUBCASE("Terminal permutation invariance") {
        auto input = make_zero_sequence_input();
        input.winding_1 = WindingType::wye;
        input.winding_2 = WindingType::wye_n;
        input.winding_3 = WindingType::delta;
        input.clock_12 = 0;
        input.clock_13 = 1;
        ThreeWindingTransformer const reference{input, rated[0], rated[1], rated[2]};
        auto const reference_params = reference.calc_param<asymmetric_t>();
        ComplexTensor<asymmetric_t> const matrix = get_sym_matrix();
        ComplexTensor<asymmetric_t> const inverse = get_sym_matrix_inv();
        DoubleComplex const reference_core = dot(inverse, reference.calc_core_param<asymmetric_t>(), matrix)(0, 0);

        std::array<std::array<size_t, 3>, 6> const permutations{{
            {0, 1, 2},
            {0, 2, 1},
            {1, 0, 2},
            {1, 2, 0},
            {2, 0, 1},
            {2, 1, 0},
        }};
        std::array<double, 3> const base_rated{rated};
        for (auto order : permutations) {
            auto permuted = permute_input(input, order);
            ThreeWindingTransformer const transformer{permuted, base_rated[order[0]], base_rated[order[1]],
                                                      base_rated[order[2]]};
            auto const actual_params = transformer.calc_param<asymmetric_t>();
            for (size_t side = 0; side != order.size(); ++side) {
                for (size_t value = 0; value != actual_params[side].value.size(); ++value) {
                    DoubleComplex const actual_zero = dot(inverse, actual_params[side].value[value], matrix)(0, 0);
                    DoubleComplex const expected_zero =
                        dot(inverse, reference_params[order[side]].value[value], matrix)(0, 0);
                    CHECK(cabs(actual_zero - expected_zero) < numerical_tolerance);
                }
            }
            DoubleComplex const actual_core = dot(inverse, transformer.calc_core_param<asymmetric_t>(), matrix)(0, 0);
            CHECK(cabs(actual_core - reference_core) < numerical_tolerance);
        }
    }

    SUBCASE("Grounded winding permutations preserve polarity") {
        auto input = make_zero_sequence_input();
        input.winding_1 = WindingType::wye_n;
        input.winding_2 = WindingType::wye_n;
        input.winding_3 = WindingType::delta;
        input.clock_12 = 2;
        input.clock_13 = 1;
        std::array<std::array<size_t, 3>, 6> const permutations{{
            {0, 1, 2},
            {0, 2, 1},
            {1, 0, 2},
            {1, 2, 0},
            {2, 0, 1},
            {2, 1, 0},
        }};
        for (auto order : permutations) {
            auto const permuted = permute_input(input, order);
            check_zero_sequence(permuted, {rated[order[0]], rated[order[1]], rated[order[2]]});
        }
    }
}

} // namespace power_grid_model
