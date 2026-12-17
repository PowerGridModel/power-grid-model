// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "branch3.hpp"

#include "../auxiliary/input.hpp"
#include "../auxiliary/update.hpp"
#include "../calculation_parameters.hpp"
#include "../common/common.hpp"
#include "../common/enum.hpp"
#include "../common/exception.hpp"
#include "../common/three_phase_tensor.hpp"
#include "base.hpp"
#include "component.hpp"
#include "transformer_utils.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <complex>
#include <cstddef>
#include <tuple>

namespace power_grid_model {

class ThreeWindingTransformer : public Branch3 {
  private:
    struct ArmParams {
        DoubleComplex z_series;
        DoubleComplex y_shunt;
        double k;
        double uk;
        double sn;
        DoubleComplex z_grounding;
    };

  public:
    using InputType = ThreeWindingTransformerInput;
    using UpdateType = ThreeWindingTransformerUpdate;
    static constexpr char const* name = "three_winding_transformer";

    explicit ThreeWindingTransformer(ThreeWindingTransformerInput const& three_winding_transformer_input,
                                     double u1_rated, double u2_rated, double u3_rated)
        : Branch3{three_winding_transformer_input},
          u1_{three_winding_transformer_input.u1},
          u2_{three_winding_transformer_input.u2},
          u3_{three_winding_transformer_input.u3},
          u1_rated_{u1_rated},
          u2_rated_{u2_rated},
          u3_rated_{u3_rated},
          sn_1_{three_winding_transformer_input.sn_1},
          sn_2_{three_winding_transformer_input.sn_2},
          sn_3_{three_winding_transformer_input.sn_3},
          uk_12_{three_winding_transformer_input.uk_12},
          uk_13_{three_winding_transformer_input.uk_13},
          uk_23_{three_winding_transformer_input.uk_23},
          pk_12_{three_winding_transformer_input.pk_12},
          pk_13_{three_winding_transformer_input.pk_13},
          pk_23_{three_winding_transformer_input.pk_23},
          i0_{three_winding_transformer_input.i0},
          p0_{three_winding_transformer_input.p0},
          i0_zero_sequence_{is_nan(three_winding_transformer_input.i0_zero_sequence)
                                ? i0_
                                : three_winding_transformer_input.i0_zero_sequence},
          p0_zero_sequence_{is_nan(three_winding_transformer_input.p0_zero_sequence)
                                ? p0_
                                : three_winding_transformer_input.p0_zero_sequence},
          winding_1_{three_winding_transformer_input.winding_1},
          winding_2_{three_winding_transformer_input.winding_2},
          winding_3_{three_winding_transformer_input.winding_3},
          clock_12_{three_winding_transformer_input.clock_12},
          clock_13_{three_winding_transformer_input.clock_13},
          tap_side_{three_winding_transformer_input.tap_side},
          tap_min_{three_winding_transformer_input.tap_min},
          tap_max_{three_winding_transformer_input.tap_max},
          tap_nom_{three_winding_transformer_input.tap_nom == na_IntS ? IntS{0}
                                                                      : three_winding_transformer_input.tap_nom},
          tap_direction_{tap_max_ > tap_min_ ? IntS{1} : IntS{-1}},
          tap_size_{three_winding_transformer_input.tap_size},
          uk_12_min_{is_nan(three_winding_transformer_input.uk_12_min) ? uk_12_
                                                                       : three_winding_transformer_input.uk_12_min},
          uk_12_max_{is_nan(three_winding_transformer_input.uk_12_max) ? uk_12_
                                                                       : three_winding_transformer_input.uk_12_max},
          uk_13_min_{is_nan(three_winding_transformer_input.uk_13_min) ? uk_13_
                                                                       : three_winding_transformer_input.uk_13_min},
          uk_13_max_{is_nan(three_winding_transformer_input.uk_13_max) ? uk_13_
                                                                       : three_winding_transformer_input.uk_13_max},
          uk_23_min_{is_nan(three_winding_transformer_input.uk_23_min) ? uk_23_
                                                                       : three_winding_transformer_input.uk_23_min},
          uk_23_max_{is_nan(three_winding_transformer_input.uk_23_max) ? uk_23_
                                                                       : three_winding_transformer_input.uk_23_max},
          pk_12_min_{is_nan(three_winding_transformer_input.pk_12_min) ? pk_12_
                                                                       : three_winding_transformer_input.pk_12_min},
          pk_12_max_{is_nan(three_winding_transformer_input.pk_12_max) ? pk_12_
                                                                       : three_winding_transformer_input.pk_12_max},
          pk_13_min_{is_nan(three_winding_transformer_input.pk_13_min) ? pk_13_
                                                                       : three_winding_transformer_input.pk_13_min},
          pk_13_max_{is_nan(three_winding_transformer_input.pk_13_max) ? pk_13_
                                                                       : three_winding_transformer_input.pk_13_max},
          pk_23_min_{is_nan(three_winding_transformer_input.pk_23_min) ? pk_23_
                                                                       : three_winding_transformer_input.pk_23_min},
          pk_23_max_{is_nan(three_winding_transformer_input.pk_23_max) ? pk_23_
                                                                       : three_winding_transformer_input.pk_23_max},
          base_i_1_{base_power_3p / u1_rated / sqrt3},
          base_i_2_{base_power_3p / u2_rated / sqrt3},
          base_i_3_{base_power_3p / u3_rated / sqrt3},
          z_grounding_1_{three_winding_transformer_input.r_grounding_1, three_winding_transformer_input.x_grounding_1},
          z_grounding_2_{three_winding_transformer_input.r_grounding_2, three_winding_transformer_input.x_grounding_2},
          z_grounding_3_{three_winding_transformer_input.r_grounding_3, three_winding_transformer_input.x_grounding_3} {
        // init tap_pos_ linter smell
        if (three_winding_transformer_input.tap_pos == na_IntS) {
            tap_pos_ =
                three_winding_transformer_input.tap_nom == na_IntS ? IntS{0} : three_winding_transformer_input.tap_nom;
        } else {
            tap_pos_ = three_winding_transformer_input.tap_pos;
        }

        if (!is_valid_clock(clock_12_, winding_1_, winding_2_)) {
            throw InvalidTransformerClock{id(), clock_12_};
        }
        if (!is_valid_clock(clock_13_, winding_1_, winding_3_)) {
            throw InvalidTransformerClock{id(), clock_13_};
        }

        // handle periodic clock input -> in range [0, 11]
        clock_12_ = map_to_cyclic_range(clock_12_, IntS{12});
        clock_13_ = map_to_cyclic_range(clock_13_, IntS{12});
        // check tap bounds
        tap_pos_ = tap_limit(tap_pos_);
    }

    // override getter
    double base_i_1() const final { return base_i_1_; }
    double base_i_2() const final { return base_i_2_; }
    double base_i_3() const final { return base_i_3_; }
    double loading_1(double s_1) const final { return s_1 / sn_1_; }
    double loading_2(double s_2) const final { return s_2 / sn_2_; }
    double loading_3(double s_3) const final { return s_3 / sn_3_; }
    // 3-way branch, phase shift = phase_node_x - phase_internal_node
    // the clock_12 and clock_13 is reverted
    // because clock_12 is the phase shift node_1 - node_2
    // and the phase shift in the math model is node_x - node_internal
    std::array<double, 3> phase_shift() const final { return {0.0, -clock_12_ * deg_30, -clock_13_ * deg_30}; }

    // getters
    constexpr IntS tap_pos() const { return tap_pos_; }
    constexpr Branch3Side tap_side() const { return tap_side_; }
    constexpr IntS tap_min() const { return tap_min_; }
    constexpr IntS tap_max() const { return tap_max_; }
    constexpr IntS tap_nom() const { return tap_nom_; }
    constexpr IntS clock_12() const { return clock_12_; }
    constexpr IntS clock_13() const { return clock_13_; }
    constexpr double i0_zero_sequence() const { return i0_zero_sequence_; }
    constexpr double p0_zero_sequence() const { return p0_zero_sequence_; }

    // setter
    constexpr bool set_tap(IntS new_tap) {
        if (new_tap == na_IntS || new_tap == tap_pos_) {
            return false;
        }
        tap_pos_ = tap_limit(new_tap);
        return true;
    }

    UpdateChange update(ThreeWindingTransformerUpdate const& update_data) {
        assert(update_data.id == this->id() || is_nan(update_data.id));
        bool const topo_changed = set_status(update_data.status_1, update_data.status_2, update_data.status_3);
        bool const param_changed = set_tap(update_data.tap_pos) || topo_changed;
        return {.topo = topo_changed, .param = param_changed};
    }

    ThreeWindingTransformerUpdate inverse(ThreeWindingTransformerUpdate update_data) const {
        assert(update_data.id == this->id() || is_nan(update_data.id));

        update_data = Branch3::inverse(update_data);
        set_if_not_nan(update_data.tap_pos, tap_pos_);

        return update_data;
    }

  private:
    // three winding transformer parameters
    double u1_;
    double u2_;
    double u3_;
    double u1_rated_;
    double u2_rated_;
    double u3_rated_;
    double sn_1_;
    double sn_2_;
    double sn_3_;
    double uk_12_;
    double uk_13_;
    double uk_23_;
    double pk_12_;
    double pk_13_;
    double pk_23_;
    double i0_;
    double p0_;
    double i0_zero_sequence_;
    double p0_zero_sequence_;
    WindingType winding_1_;
    WindingType winding_2_;
    WindingType winding_3_;
    IntS clock_12_;
    IntS clock_13_;
    Branch3Side tap_side_;
    IntS tap_pos_;
    IntS tap_min_;
    IntS tap_max_;
    IntS tap_nom_;
    IntS tap_direction_;
    double tap_size_;
    double uk_12_min_;
    double uk_12_max_;
    double uk_13_min_;
    double uk_13_max_;
    double uk_23_min_;
    double uk_23_max_;
    double pk_12_min_;
    double pk_12_max_;
    double pk_13_min_;
    double pk_13_max_;
    double pk_23_min_;
    double pk_23_max_;

    // calculation parameters
    double base_i_1_;
    double base_i_2_;
    double base_i_3_;
    DoubleComplex z_grounding_1_;
    DoubleComplex z_grounding_2_;
    DoubleComplex z_grounding_3_;

    constexpr IntS tap_limit(IntS new_tap) const {
        new_tap = std::min(new_tap, std::max(tap_max_, tap_min_));
        new_tap = std::max(new_tap, std::min(tap_max_, tap_min_));
        return new_tap;
    }

    std::array<double, 3> tapped_voltages() const {
        std::array<double, 3> voltage{u1_, u2_, u3_};
        double const tap_change = tap_direction_ * (tap_pos_ - tap_nom_) * tap_size_;
        switch (tap_side_) {
        case Branch3Side::side_1:
            voltage[0] += tap_change;
            break;
        case Branch3Side::side_2:
            voltage[1] += tap_change;
            break;
        case Branch3Side::side_3:
            voltage[2] += tap_change;
            break;
        default:
            throw BadDataEnumValueError{"tapped_voltages(Branch3Side)", tap_side_};
        }
        return voltage;
    }

    std::tuple<double, double, double> calculate_uk() const {
        // adjust uk for tap from min to max range
        double const uk_12_tap =
            tap_adjust_impedance(tap_pos_, tap_min_, tap_max_, tap_nom_, uk_12_, uk_12_min_, uk_12_max_);
        double const uk_13_tap =
            tap_adjust_impedance(tap_pos_, tap_min_, tap_max_, tap_nom_, uk_13_, uk_13_min_, uk_13_max_);
        double const uk_23_tap =
            tap_adjust_impedance(tap_pos_, tap_min_, tap_max_, tap_nom_, uk_23_, uk_23_min_, uk_23_max_);

        // convert all short circuit voltages relative to side 1
        double const uk_12 = uk_12_tap * sn_1_ / std::min(sn_1_, sn_2_);
        double const uk_13 = uk_13_tap * sn_1_ / std::min(sn_1_, sn_3_);
        double const uk_23 = uk_23_tap * sn_1_ / std::min(sn_2_, sn_3_);

        // delta-wye conversion (12, 13, 23 -> 1, 2, 3)
        double const uk_T1_prime = 0.5 * (uk_12 + uk_13 - uk_23);
        double const uk_T2_prime = 0.5 * (uk_12 + uk_23 - uk_13);
        double const uk_T3_prime = 0.5 * (uk_13 + uk_23 - uk_12);

        // transform short circuit voltages back to their own voltage level
        double const uk_T1 = uk_T1_prime;
        double const uk_T2 = uk_T2_prime * (sn_2_ / sn_1_);
        double const uk_T3 = uk_T3_prime * (sn_3_ / sn_1_);
        return std::make_tuple(uk_T1, uk_T2, uk_T3);
    }

    std::tuple<double, double, double> calculate_pk() const {
        // adjust pk for tap from min to max range
        double const pk_12_tap =
            tap_adjust_impedance(tap_pos_, tap_min_, tap_max_, tap_nom_, pk_12_, pk_12_min_, pk_12_max_);
        double const pk_13_tap =
            tap_adjust_impedance(tap_pos_, tap_min_, tap_max_, tap_nom_, pk_13_, pk_13_min_, pk_13_max_);
        double const pk_23_tap =
            tap_adjust_impedance(tap_pos_, tap_min_, tap_max_, tap_nom_, pk_23_, pk_23_min_, pk_23_max_);

        // convert all short circuit losses relative to side 1
        double const pk_12 = pk_12_tap * (sn_1_ / std::min(sn_1_, sn_2_)) * (sn_1_ / std::min(sn_1_, sn_2_));
        double const pk_13 = pk_13_tap * (sn_1_ / std::min(sn_1_, sn_3_)) * (sn_1_ / std::min(sn_1_, sn_3_));
        double const pk_23 = pk_23_tap * (sn_1_ / std::min(sn_2_, sn_3_)) * (sn_1_ / std::min(sn_2_, sn_3_));

        // delta-wye conversion (12, 13, 23 -> 1, 2, 3)
        double const pk_T1_prime = 0.5 * (pk_12 + pk_13 - pk_23);
        double const pk_T2_prime = 0.5 * (pk_12 + pk_23 - pk_13);
        double const pk_T3_prime = 0.5 * (pk_13 + pk_23 - pk_12);

        // transform short circuit losses back to their own power level
        double const pk_T1 = pk_T1_prime;
        double const pk_T2 = pk_T2_prime * (sn_2_ / sn_1_) * (sn_2_ / sn_1_);
        double const pk_T3 = pk_T3_prime * (sn_3_ / sn_1_) * (sn_3_ / sn_1_);
        return std::make_tuple(pk_T1, pk_T2, pk_T3);
    }

    std::array<ArmParams, 3> arm_params() const {
        auto const [u1, u2, u3] = tapped_voltages();
        auto const [uk_1, uk_2, uk_3] = calculate_uk();
        auto const [pk_1, pk_2, pk_3] = calculate_pk();
        std::array<double, 3> const voltage{u1, u2, u3};
        std::array<double, 3> const rated_voltage{u1_rated_, u2_rated_, u3_rated_};
        std::array<double, 3> const uk{uk_1, uk_2, uk_3};
        std::array<double, 3> const pk{pk_1, pk_2, pk_3};
        std::array<double, 3> const sn{sn_1_, sn_2_, sn_3_};
        std::array<DoubleComplex, 3> const grounding{
            calculate_z_pu(z_grounding_1_, u1_rated_),
            calculate_z_pu(z_grounding_2_, u2_rated_),
            calculate_z_pu(z_grounding_3_, u3_rated_),
        };

        double const base_y = base_power_3p / u1_rated_ / u1_rated_;
        double const y_shunt_abs = i0_ * sn_1_ / u1 / u1 / base_y;
        double const g_shunt = p0_ / u1 / u1 / base_y;
        double const b_shunt_squared = y_shunt_abs * y_shunt_abs - g_shunt * g_shunt;
        DoubleComplex const y_shunt{g_shunt, b_shunt_squared > 0.0 ? -std::sqrt(b_shunt_squared) : 0.0};

        std::array<ArmParams, 3> result;
        for (size_t i = 0; i != result.size(); ++i) {
            double const z_abs = cabs(uk[i]) * u1 * u1 / sn[i];
            double const z_real = pk[i] * u1 * u1 / sn[i] / sn[i];
            double const z_imag_squared = z_abs * z_abs - z_real * z_real;
            double const uk_sign = uk[i] >= 0.0 ? 1.0 : -1.0;
            DoubleComplex const z_series =
                (DoubleComplex{z_real, uk_sign * (z_imag_squared > 0.0 ? std::sqrt(z_imag_squared) : 0.0)} *
                 base_power_3p / (u1_rated_ * u1_rated_));
            double const k = (voltage[i] / u1) / (rated_voltage[i] / u1_rated_);
            result[i] = {.z_series = z_series,
                         .y_shunt = i == 0 ? y_shunt : DoubleComplex{},
                         .k = k,
                         .uk = uk[i],
                         .sn = sn[i],
                         .z_grounding = grounding[i] / k / k};
        }
        return result;
    }

    static DoubleComplex calculate_z_pu(DoubleComplex z, double rated_voltage) {
        z.real(is_nan(z.real()) ? 0.0 : z.real());
        z.imag(is_nan(z.imag()) ? 0.0 : z.imag());
        double const base_z = rated_voltage * rated_voltage / base_power_3p;
        return z / base_z;
    }

    static BranchCalcParam<symmetric_t> positive_sequence_arm_param(ArmParams const& arm, bool connected,
                                                                    double phase_shift) {
        DoubleComplex const y_series = 1.0 / arm.z_series;
        DoubleComplex const tap_ratio = arm.k * std::exp(1.0i * phase_shift);
        BranchCalcParam<symmetric_t> result{};
        if (!connected) {
            if (cabs(arm.y_shunt) >= numerical_tolerance) {
                result.ytt() = 0.5 * arm.y_shunt + 1.0 / (arm.z_series + 2.0 / arm.y_shunt);
            }
            return result;
        }
        result.ytt() = y_series + 0.5 * arm.y_shunt;
        result.yff() = result.ytt() / arm.k / arm.k;
        result.yft() = -y_series / conj(tap_ratio);
        result.ytf() = -y_series / tap_ratio;
        return result;
    }

    std::array<BranchCalcParam<symmetric_t>, 3> positive_sequence_arm_params(bool negative) const {
        std::array<ArmParams, 3> const arm = arm_params();
        std::array<bool, 3> const connected{status_1(), status_2(), status_3()};
        std::array<double, 3> phase_shift{0.0, -clock_12_ * deg_30, -clock_13_ * deg_30};
        if (negative) {
            for (double& phase : phase_shift) {
                phase = -phase;
            }
        }
        std::array<BranchCalcParam<symmetric_t>, 3> result{};
        for (size_t i = 0; i != result.size(); ++i) {
            result[i] = positive_sequence_arm_param(arm[i], connected[i], phase_shift[i]);
        }
        return result;
    }

    DoubleComplex zero_sequence_core_admittance() const {
        double const y_abs = i0_zero_sequence_ * sn_1_ / base_power_3p;
        double const g = p0_zero_sequence_ / base_power_3p;
        double const b_squared = y_abs * y_abs - g * g;
        return {g, b_squared > 0.0 ? -std::sqrt(b_squared) : 0.0};
    }

    std::array<double, 3> zero_sequence_polarity() const {
        std::array<WindingType, 3> const winding{winding_1_, winding_2_, winding_3_};
        std::array<IntS, 3> const clock{0, clock_12_, clock_13_};
        auto const* const anchor = std::ranges::find(winding, WindingType::wye_n);
        std::array<double, 3> polarity{1.0, 1.0, 1.0};
        if (anchor == winding.end()) {
            return polarity;
        }
        auto const anchor_clock = clock[static_cast<size_t>(anchor - winding.begin())];
        for (size_t i = 0; i != winding.size(); ++i) {
            if (winding[i] != WindingType::wye_n) {
                continue;
            }
            IntS const relative_clock = map_to_cyclic_range(static_cast<IntS>(clock[i] - anchor_clock), IntS{12});
            polarity[i] = relative_clock % 4 == 0 ? 1.0 : -1.0;
        }
        return polarity;
    }

    std::array<BranchCalcParam<symmetric_t>, 3> zero_sequence_arm_param() const {
        std::array<ArmParams, 3> const arm = arm_params();
        std::array<WindingType, 3> const winding{winding_1_, winding_2_, winding_3_};
        std::array<bool, 3> const connected{status_1(), status_2(), status_3()};
        std::array<double, 3> const polarity = zero_sequence_polarity();
        std::array<BranchCalcParam<symmetric_t>, 3> result{};

        for (size_t i = 0; i != result.size(); ++i) {
            switch (winding[i]) {
            case WindingType::wye_n:
                if (connected[i]) {
                    DoubleComplex const y = 1.0 / (arm[i].z_series + 3.0 * arm[i].z_grounding);
                    DoubleComplex const tau = arm[i].k * polarity[i];
                    result[i].yff() = y / arm[i].k / arm[i].k;
                    result[i].yft() = -y / conj(tau);
                    result[i].ytf() = -y / tau;
                    result[i].ytt() = y;
                }
                break;
            case WindingType::wye:
                break;
            case WindingType::delta:
                result[i].ytt() = 1.0 / arm[i].z_series;
                break;
            case WindingType::zigzag:
                break;
            case WindingType::zigzag_n:
                if (connected[i]) {
                    DoubleComplex const z = 0.1 * arm[i].z_series + 3.0 * arm[i].z_grounding;
                    result[i].yff() = (1.0 / z) / arm[i].k / arm[i].k;
                }
                break;
            default:
                throw BadDataEnumValueError{"zero_sequence_arm_param(WindingType)", winding[i]};
            }
        }

        bool const core_has_physical_ground = cabs(zero_sequence_core_admittance()) != 0.0 ||
                                              std::ranges::find(winding, WindingType::delta) != winding.end();
        for (size_t i = 0; i != result.size(); ++i) {
            bool const floating_terminal = winding[i] == WindingType::wye || winding[i] == WindingType::zigzag ||
                                           winding[i] == WindingType::delta ||
                                           (winding[i] == WindingType::wye_n && !core_has_physical_ground);
            if (connected[i] && floating_terminal && arm[i].uk != 0.0) {
                double const low_susceptance =
                    -transformer_low_susceptance_ratio * arm[i].sn / base_power_3p / cabs(arm[i].uk);
                result[i].yff() += DoubleComplex{0.0, low_susceptance};
            }
        }
        return result;
    }

    // calculate branch parameters
    std::array<BranchCalcParam<symmetric_t>, 3> sym_calc_param() const final {
        return positive_sequence_arm_params(false);
    }
    std::array<BranchCalcParam<asymmetric_t>, 3> asym_calc_param() const final {
        std::array<BranchCalcParam<asymmetric_t>, 3> result{};
        std::array<BranchCalcParam<symmetric_t>, 3> const positive = positive_sequence_arm_params(false);
        std::array<BranchCalcParam<symmetric_t>, 3> const negative = positive_sequence_arm_params(true);
        std::array<BranchCalcParam<symmetric_t>, 3> const zero_sequence = zero_sequence_arm_param();
        ComplexTensor<asymmetric_t> const sym_matrix = get_sym_matrix();
        ComplexTensor<asymmetric_t> const sym_matrix_inv = get_sym_matrix_inv();
        for (size_t i = 0; i != result.size(); ++i) {
            for (size_t value = 0; value != result[i].value.size(); ++value) {
                ComplexTensor<asymmetric_t> y012{};
                y012 << zero_sequence[i].value[value], 0.0, 0.0, 0.0, positive[i].value[value], 0.0, 0.0, 0.0,
                    negative[i].value[value];
                result[i].value[value] = dot(sym_matrix, y012, sym_matrix_inv);
            }
        }
        return result;
    }
    ComplexTensor<asymmetric_t> asym_calc_core_param() const final {
        ComplexTensor<asymmetric_t> y012;
        y012 << zero_sequence_core_admittance(), 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0;
        return dot(get_sym_matrix(), y012, get_sym_matrix_inv());
    }
};

static_assert(transformer_c<ThreeWindingTransformer>);

} // namespace power_grid_model
