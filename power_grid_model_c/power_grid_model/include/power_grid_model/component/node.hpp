// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#ifndef PGM_CXX_MODULE_PURVIEW
#include "base.hpp"
#endif

#ifndef PGM_CXX_MODULE_PURVIEW
#include "../auxiliary/input.hpp"
#include "../auxiliary/output.hpp"
#include "../auxiliary/update.hpp"
#include "../common/common.hpp"
#include "../common/enum.hpp"
#include "../common/three_phase_tensor.hpp"
#include "component.hpp"
#endif

namespace power_grid_model {

class Node final : public Base {
  public:
    using InputType = NodeInput;
    template <symmetry_tag sym> using OutputType = NodeOutput<sym>;
    using ShortCircuitOutputType = NodeShortCircuitOutput;
    static constexpr char const* name = "node";
    constexpr inline ComponentType math_model_type() const override { return ComponentType::node; }

    explicit inline Node(NodeInput const& node_input) : Base{node_input}, u_rated_{node_input.u_rated} {}

    // update node, nothing happens here
    static constexpr inline UpdateChange update(BaseUpdate const& /* update_data */) {
        return {.topo = false, .param = false};
    }
    static constexpr inline BaseUpdate inverse(BaseUpdate update_data) { return update_data; }

    // energized
    template <symmetry_tag sym>
    inline NodeOutput<sym> get_output(ComplexValue<sym> const& u_pu, ComplexValue<sym> const& bus_injection) const {
        NodeOutput<sym> output{};
        static_cast<BaseOutput&>(output) = base_output(true);
        output.u_pu = cabs(u_pu);
        output.u = u_scale<sym> * u_rated_ * output.u_pu;
        output.u_angle = arg(u_pu);
        output.p = base_power<sym> * real(bus_injection);
        output.q = base_power<sym> * imag(bus_injection);
        return output;
    }

    inline NodeShortCircuitOutput get_sc_output(ComplexValue<asymmetric_t> const& u_pu) const {
        NodeShortCircuitOutput output{};
        static_cast<BaseOutput&>(output) = base_output(true);
        output.u_pu = cabs(u_pu);
        output.u = u_scale<asymmetric_t> * u_rated_ * output.u_pu;
        output.u_angle = arg(u_pu);

        return output;
    }
    inline NodeShortCircuitOutput get_sc_output(ComplexValue<symmetric_t> const& u_pu) const {
        // Convert the input positive sequence voltage to phase voltage
        ComplexValue<asymmetric_t> const uabc_pu{u_pu};
        return get_sc_output(uabc_pu);
    }
    template <symmetry_tag sym> inline NodeOutput<sym> get_null_output() const {
        NodeOutput<sym> output{.u_pu = {}, .u = {}, .u_angle = {}, .p = {}, .q = {}};
        static_cast<BaseOutput&>(output) = base_output(false);
        return output;
    }

    inline NodeShortCircuitOutput get_null_sc_output() const {
        NodeShortCircuitOutput output{.u_pu = {}, .u = {}, .u_angle = {}};
        static_cast<BaseOutput&>(output) = base_output(false);
        return output;
    }

    constexpr inline double u_rated() const { return u_rated_; }
    constexpr inline bool energized(bool is_connected_to_source) const override { return is_connected_to_source; }

  private:
    double u_rated_;
};

} // namespace power_grid_model
