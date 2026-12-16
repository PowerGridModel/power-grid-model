// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "branch.hpp"
#include "transformer_utils.hpp"

#include "../auxiliary/input.hpp"
#include "../auxiliary/update.hpp"
#include "../calculation_parameters.hpp"
#include "../common/common.hpp"
#include "../common/enum.hpp"
#include "../common/exception.hpp"
#include "../common/three_phase_tensor.hpp"
#include "component.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <complex>
#include <cstddef>
#include <utility>

namespace power_grid_model {

class Transformer : public Branch {
  private:
    struct TransformerParams {
        DoubleComplex y_series{};
        DoubleComplex y_shunt{};
        DoubleComplex y0_shunt{};
        double k{1.0};
    };

  public:
    using InputType = TransformerInput;
    using UpdateType = TransformerUpdate;
    static constexpr char const* name = "transformer";

    explicit Transformer(TransformerInput const& transformer_input, double u1_rated, double u2_rated)
        : Branch{transformer_input},
          u1_{transformer_input.u1},
          u2_{transformer_input.u2},
          sn_{transformer_input.sn},
          tap_size_{transformer_input.tap_size},
          uk_{transformer_input.uk},
          pk_{transformer_input.pk},
          i0_{transformer_input.i0},
          p0_{transformer_input.p0},
          i0_zero_sequence_{is_nan(transformer_input.i0_zero_sequence) ? i0_ : transformer_input.i0_zero_sequence},
          p0_zero_sequence_{is_nan(transformer_input.p0_zero_sequence)
                                ? p0_ + pk_ * (i0_zero_sequence_ * i0_zero_sequence_ - i0_ * i0_)
                                : transformer_input.p0_zero_sequence},
          winding_from_{transformer_input.winding_from},
          winding_to_{transformer_input.winding_to},
          clock_{transformer_input.clock},
          tap_side_{transformer_input.tap_side},
          tap_min_{transformer_input.tap_min},
          tap_max_{transformer_input.tap_max},
          tap_nom_{transformer_input.tap_nom == na_IntS ? IntS{0} : transformer_input.tap_nom},
          tap_direction_{tap_max_ > tap_min_ ? IntS{1} : IntS{-1}},
          uk_min_{is_nan(transformer_input.uk_min) ? uk_ : transformer_input.uk_min},
          uk_max_{is_nan(transformer_input.uk_max) ? uk_ : transformer_input.uk_max},
          pk_min_{is_nan(transformer_input.pk_min) ? pk_ : transformer_input.pk_min},
          pk_max_{is_nan(transformer_input.pk_max) ? pk_ : transformer_input.pk_max},
          base_i_from_{base_power_3p / u1_rated / sqrt3},
          base_i_to_{base_power_3p / u2_rated / sqrt3},
          nominal_ratio_{u1_rated / u2_rated},
          z_grounding_from_{
              calculate_z_pu(transformer_input.r_grounding_from, transformer_input.x_grounding_from, u1_rated)},
          z_grounding_to_{
              calculate_z_pu(transformer_input.r_grounding_to, transformer_input.x_grounding_to, u2_rated)} {
        // init tap_pos_ linter smell
        if (transformer_input.tap_pos == na_IntS) {
            tap_pos_ = transformer_input.tap_nom == na_IntS ? IntS{0} : transformer_input.tap_nom;
        } else {
            tap_pos_ = transformer_input.tap_pos;
        }

        if (!is_valid_clock(clock_, winding_from_, winding_to_)) {
            throw InvalidTransformerClock{id(), clock_};
        }

        // handle periodic clock input -> in range [0, 11]
        clock_ = map_to_cyclic_range(clock_, IntS{12});
        // check tap bounds
        tap_pos_ = tap_limit(tap_pos_);
    }

    // override getter
    double base_i_from() const final { return base_i_from_; }
    double base_i_to() const final { return base_i_to_; }
    double loading(double max_s, double /* max_i */) const final { return max_s / sn_; };
    // phase shift is theta_from - theta_to
    double phase_shift() const final { return clock_ * deg_30; }
    // getters
    constexpr IntS tap_pos() const { return tap_pos_; }
    constexpr BranchSide tap_side() const { return tap_side_; }
    constexpr IntS tap_min() const { return tap_min_; }
    constexpr IntS tap_max() const { return tap_max_; }
    constexpr IntS tap_nom() const { return tap_nom_; }
    constexpr IntS clock() const { return clock_; }

    // setter
    constexpr bool set_tap(IntS new_tap) {
        if (new_tap == na_IntS || new_tap == tap_pos_) {
            return false;
        }
        tap_pos_ = tap_limit(new_tap);
        return true;
    }

    // update for transformer, hide default update for branch
    UpdateChange update(TransformerUpdate const& update_data) {
        assert(update_data.id == this->id() || is_nan(update_data.id));
        bool const topo_changed = set_status(update_data.from_status, update_data.to_status);
        bool const param_changed = set_tap(update_data.tap_pos) || topo_changed;
        return {.topo = topo_changed, .param = param_changed};
    }

    TransformerUpdate inverse(TransformerUpdate update_data) const {
        assert(update_data.id == this->id() || is_nan(update_data.id));

        update_data = Branch::inverse(update_data);
        set_if_not_nan(update_data.tap_pos, tap_pos_);

        return update_data;
    }

  private:
    // transformer parameter
    double u1_;
    double u2_;
    double sn_;
    double tap_size_;
    double uk_;
    double pk_;
    double i0_;
    double p0_;
    double i0_zero_sequence_;
    double p0_zero_sequence_;
    WindingType winding_from_;
    WindingType winding_to_;
    IntS clock_;
    BranchSide tap_side_;
    IntS tap_pos_;
    IntS tap_min_;
    IntS tap_max_;
    IntS tap_nom_;
    IntS tap_direction_;
    double uk_min_;
    double uk_max_;
    double pk_min_;
    double pk_max_;

    // calculation parameter
    double base_i_from_;
    double base_i_to_;
    double nominal_ratio_;
    DoubleComplex z_grounding_from_;
    DoubleComplex z_grounding_to_;

    // calculate z in per unit with NaN detection
    static DoubleComplex calculate_z_pu(double r, double x, double u) {
        r = is_nan(r) ? 0 : r;
        x = is_nan(x) ? 0 : x;
        double const base_z = u * u / base_power_3p;
        return {r / base_z, x / base_z};
    }

    BranchCalcParam<symmetric_t> calc_param_y_sym_t(DoubleComplex const& y_series, DoubleComplex const& y_shunt,
                                                    DoubleComplex const& z_grounding_from,
                                                    DoubleComplex const& z_grounding_to,
                                                    DoubleComplex const& tap_ratio) const {
        double const tap = cabs(tap_ratio);
        DoubleComplex const z_series = 1.0 / y_series;
        // The available leakage impedance is split equally between the two winding legs.
        DoubleComplex const y_from = 1.0 / (0.5 * z_series + 3.0 * z_grounding_from / tap / tap);
        DoubleComplex const y_to = 1.0 / (0.5 * z_series + 3.0 * z_grounding_to);

        BranchCalcParam<symmetric_t> param{};
        if (!edge_status()) {
            if (from_status()) {
                param.yff() = (y_from * y_shunt / (y_from + y_shunt)) / tap / tap;
            } else if (to_status()) {
                param.ytt() = y_to * y_shunt / (y_to + y_shunt);
            }
            return param;
        }

        DoubleComplex const denominator = y_from + y_to + y_shunt;
        param.yff() = (y_from * (y_to + y_shunt) / denominator) / tap / tap;
        param.yft() = (-y_from * y_to / denominator) / conj(tap_ratio);
        param.ytf() = (-y_from * y_to / denominator) / tap_ratio;
        param.ytt() = y_to * (y_from + y_shunt) / denominator;
        return param;
    }

    constexpr IntS tap_limit(IntS new_tap) const {
        new_tap = std::min(new_tap, std::max(tap_max_, tap_min_));
        new_tap = std::max(new_tap, std::min(tap_max_, tap_min_));
        return new_tap;
    }

    // calculate transformer parameter
    TransformerParams transformer_params() const {
        double const base_y_to = base_i_to_ * base_i_to_ / base_power_1p;
        // off nominal tap ratio
        auto const [u1, u2] = [this]() {
            double result_u1 = u1_;
            double result_u2 = u2_;
            if (tap_side_ == BranchSide::from) {
                result_u1 += tap_direction_ * (tap_pos_ - tap_nom_) * tap_size_;
            } else {
                result_u2 += tap_direction_ * (tap_pos_ - tap_nom_) * tap_size_;
            }
            return std::pair{result_u1, result_u2};
        }();
        double const k = (u1 / u2) / nominal_ratio_;
        // pk and uk
        double const uk = tap_adjust_impedance(tap_pos_, tap_min_, tap_max_, tap_nom_, uk_, uk_min_, uk_max_);
        double const pk = tap_adjust_impedance(tap_pos_, tap_min_, tap_max_, tap_nom_, pk_, pk_min_, pk_max_);

        // series
        DoubleComplex z_series{};
        DoubleComplex y_series{};
        // sign of uk
        // uk can be negative for artificial transformer from 3-winding
        // in this case, the imaginary part of z_series should be negative
        double const uk_sign = (uk >= 0) ? 1.0 : -1.0;
        // Z = abs(uk)*U2^2/S // NOSONAR(S125)
        double const z_series_abs = cabs(uk) * u2 * u2 / sn_;
        // R = pk * U2^2/S^2 // NOSONAR(S125)
        // pk can be negative for aritificual transformer from 3-winding
        // in this case, the real part of z_series should be negative
        z_series.real(pk * u2 * u2 / sn_ / sn_);
        // X = uk_sign * sqrt(Z^2 - R^2) // NOSONAR(S125)
        auto const z_series_imag_squared = z_series_abs * z_series_abs - z_series.real() * z_series.real();
        z_series.imag(uk_sign * (z_series_imag_squared > 0.0 ? std::sqrt(z_series_imag_squared) : 0.0));
        // y series
        y_series = (1.0 / z_series) / base_y_to;

        // shunt
        DoubleComplex y_shunt;
        // Y = I0 / (U2/sqrt3) = i0 * (S / sqrt3 / U2) / (U2/sqrt3) = i0 * S * / U2 / U2 // NOSONAR(S125)
        double const y_shunt_abs = i0_ * sn_ / u2 / u2;
        // G = P0 / (U2^2) // NOSONAR(S125)
        y_shunt.real(p0_ / u2 / u2);
        auto const y_shunt_imag_squared = y_shunt_abs * y_shunt_abs - y_shunt.real() * y_shunt.real();
        y_shunt.imag(y_shunt_imag_squared > 0.0 ? -std::sqrt(y_shunt_imag_squared) : 0.0);
        y_shunt = y_shunt / base_y_to;

        // shunt zero sequence
        DoubleComplex y0_shunt;
        // Y0 = I0_0 / (U2/sqrt3) = i0_zero_sequence_ * (S / sqrt3 / U2) / (U2/sqrt3) = i0_zero_sequence_ * S / U2 /
        // U2
        double const y0_shunt_abs = i0_zero_sequence_ * sn_ / u2 / u2;
        // G0 = P0_0 / (U2^2)
        y0_shunt.real(p0_zero_sequence_ / u2 / u2);
        auto const y0_shunt_imag_squared = y0_shunt_abs * y0_shunt_abs - y0_shunt.real() * y0_shunt.real();
        y0_shunt.imag(y0_shunt_imag_squared > 0.0 ? -std::sqrt(y0_shunt_imag_squared) : 0.0);
        y0_shunt = y0_shunt / base_y_to;

        // return
        return TransformerParams{.y_series = y_series, .y_shunt = y_shunt, .y0_shunt = y0_shunt, .k = k};
    }

    // branch param
    BranchCalcParam<symmetric_t> sym_calc_param() const final {
        auto const [y_series, y_shunt, y0_shunt, k] = transformer_params();
        return calc_param_y_sym(y_series, y_shunt, k * std::exp(1.0i * (clock_ * deg_30)));
    }
    BranchCalcParam<asymmetric_t> asym_calc_param() const final {
        auto const [y_series, y_shunt, y0_shunt, k] = transformer_params();
        // positive sequence
        auto const param1 = calc_param_y_sym(y_series, y_shunt, k * std::exp(1.0i * (clock_ * deg_30)));
        // negative sequence
        auto const param2 = calc_param_y_sym(y_series, y_shunt, k * std::exp(1.0i * (-clock_ * deg_30)));
        // zero sequence, default zero
        BranchCalcParam<symmetric_t> param0{};
        // YNyn
        if (winding_from_ == WindingType::wye_n && winding_to_ == WindingType::wye_n) {
            double phase_shift_0 = 0.0;
            // flip sign for reverse connected
            if (clock_ == 2 || clock_ == 6 || clock_ == 10) {
                phase_shift_0 = 6.0 * deg_30;
            }
            param0 = calc_param_y_sym_t(y_series, y0_shunt, z_grounding_from_, z_grounding_to_,
                                        k * std::exp(1.0i * phase_shift_0));
        }
        // YN*
        else if (winding_from_ == WindingType::wye_n && from_status()) {
            // ground path always possible via magnetization branch
            DoubleComplex y0 = y0_shunt;
            if (winding_to_ == WindingType::delta) {
                // additional path via zk
                y0 += y_series;
            }
            if (y0 != DoubleComplex{0.0, 0.0}) {
                // avoid division by zero
                DoubleComplex const z0 = 1.0 / y0 + 3.0 * z_grounding_from_ / k / k;
                y0 = 1.0 / z0;
                param0.yff() = y0 / k / k;
            }
        }
        // *yn
        else if (winding_to_ == WindingType::wye_n && to_status()) {
            // ground path always possible via magnetization branch
            DoubleComplex y0 = y0_shunt;
            if (winding_from_ == WindingType::delta) {
                // additional path via zk
                y0 += y_series;
            }
            if (y0 != DoubleComplex{0.0, 0.0}) {
                // avoid division by zero
                DoubleComplex const z0 = 1.0 / y0 + 3.0 * z_grounding_to_;
                y0 = 1.0 / z0;
                param0.ytt() = y0;
            }
        }
        // ZN*
        // Zero sequence impedance of zigzag winding is approximately 10% of positive sequence impedance
        if (winding_from_ == WindingType::zigzag_n && from_status()) {
            DoubleComplex const z0_series = (1.0 / y_series) * 0.1 + 3.0 * z_grounding_from_ / k / k;
            DoubleComplex const y0_series = 1.0 / z0_series;
            param0.yff() = y0_series / k / k;
        }
        // *zn
        if (winding_to_ == WindingType::zigzag_n && to_status()) {
            DoubleComplex const z0_series = (1.0 / y_series) * 0.1 + 3.0 * z_grounding_to_;
            DoubleComplex const y0_series = 1.0 / z0_series;
            param0.ytt() = y0_series;
        }

        auto const low_susceptance = -transformer_low_susceptance_ratio * sn_ / base_power_3p / uk_;
        auto const zero_seq_available = [](WindingType this_side, WindingType other_side) {
            using enum WindingType;
            switch (this_side) {
            case wye_n:
                return other_side == wye_n || other_side == delta;
            case zigzag_n:
                return true;
            default:
                return false;
            }
        };
        bool const zero_seq_available_from = zero_seq_available(winding_from_, winding_to_);
        bool const zero_seq_available_to = zero_seq_available(winding_to_, winding_from_);
        if (!zero_seq_available_from && from_status()) {
            param0.yff() += DoubleComplex{0.0, low_susceptance};
        }
        if (!zero_seq_available_to && to_status()) {
            param0.ytt() += DoubleComplex{0.0, low_susceptance};
        }

        // for the rest param0 is zero
        // calculate yabc
        ComplexTensor<asymmetric_t> const sym_matrix = get_sym_matrix();
        ComplexTensor<asymmetric_t> const sym_matrix_inv = get_sym_matrix_inv();
        BranchCalcParam<asymmetric_t> param;
        for (size_t i = 0; i != 4; ++i) {
            // Yabc = A * Y012 * A^-1
            ComplexTensor<asymmetric_t> y012;
            y012 << param0.value[i], 0.0, 0.0, 0.0, param1.value[i], 0.0, 0.0, 0.0, param2.value[i];
            param.value[i] = dot(sym_matrix, y012, sym_matrix_inv);
        }

        return param;
    }
};

static_assert(transformer_c<Transformer>);

} // namespace power_grid_model
