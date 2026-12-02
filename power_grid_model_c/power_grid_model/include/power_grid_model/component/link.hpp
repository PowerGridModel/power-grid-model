// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#ifndef PGM_CXX_MODULE_PURVIEW
#include "edge.hpp"
#endif

#ifndef PGM_CXX_MODULE_PURVIEW
#include "../auxiliary/input.hpp"
#include "../auxiliary/update.hpp"
#include "../calculation_parameters.hpp"
#include "../common/common.hpp"
#endif

namespace power_grid_model {

class Link final : public Edge {
  public:
    using InputType = LinkInput;
    using UpdateType = BranchUpdate;
    static constexpr char const* name = "link";

    inline ComponentType math_model_type() const override { return ComponentType::link; }

    explicit inline Link(LinkInput const& link_input, double u1, double u2)
        : Edge{link_input}, base_i_from_{base_power_3p / u1 / sqrt3}, base_i_to_{base_power_3p / u2 / sqrt3} {}

    // override getter
    inline double base_i_from() const override { return base_i_from_; }
    inline double base_i_to() const override { return base_i_to_; }
    inline double loading(double /* max_s */, double /* max_i */) const override { return 0.0; };
    inline double phase_shift() const override { return 0.0; }

    template <symmetry_tag sym> inline BranchOutput<sym> get_energized_zero_output() const {
        BranchOutput<sym> output = get_null_output<sym>();
        static_cast<BaseOutput&>(output) = base_output(true);
        return output;
    }

    inline BranchShortCircuitOutput get_energized_zero_sc_output() const {
        BranchShortCircuitOutput output = get_null_sc_output();
        static_cast<BaseOutput&>(output) = base_output(true);
        return output;
    }

  private:
    double base_i_from_;
    double base_i_to_;
    inline BranchCalcParam<symmetric_t> sym_calc_param() const override { return calc_param_y_sym(y_link, 0.0, 1.0); }
    inline BranchCalcParam<asymmetric_t> asym_calc_param() const override {
        return calc_param_y_asym(y_link, 0.0, y_link, 0.0, 1.0);
    }
};
} // namespace power_grid_model
