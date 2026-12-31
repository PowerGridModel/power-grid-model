// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "base.hpp"

#include "../auxiliary/input.hpp"
#include "../auxiliary/output.hpp"
#include "../auxiliary/update.hpp"
#include "../common/common.hpp"
#include "../common/enum.hpp"
#include "../common/exception.hpp"
#include "../common/three_phase_tensor.hpp"
#include "component.hpp"

#include <cmath>
#include <complex>
#include <optional>

namespace power_grid_model {

class Node final : public Base {
  public:
    using InputType = NodeInput;
    using UpdateType = NodeUpdate;
    template <symmetry_tag sym> using OutputType = NodeOutput<sym>;
    using ShortCircuitOutputType = NodeShortCircuitOutput;
    static constexpr char const* name = "node";
    constexpr ComponentType math_model_type() const override { return ComponentType::node; }

    explicit Node(NodeInput const& node_input)
        : Base{node_input}, u_rated_{node_input.u_rated}, u_pu_{node_input.u_pu}, u_angle_{node_input.u_angle} {}

    UpdateChange update(NodeUpdate const& update_data) {
        assert(update_data.id == this->id() || is_nan(update_data.id));
        if (!is_nan(update_data.u_pu)) {
            u_pu_ = update_data.u_pu;
        }
        if (!is_nan(update_data.u_angle)) {
            u_angle_ = update_data.u_angle;
        }
        return {.topo = false, .param = false};
    }
    UpdateChange restore(NodeUpdate const& update_data) {
        assert(update_data.id == this->id() || is_nan(update_data.id));
        u_pu_ = update_data.u_pu;
        u_angle_ = update_data.u_angle;
        return {.topo = false, .param = false};
    }
    NodeUpdate inverse(NodeUpdate update_data) const {
        assert(update_data.id == this->id() || is_nan(update_data.id));
        update_data.u_pu = u_pu_;
        update_data.u_angle = u_angle_;
        return update_data;
    }

    // energized
    template <symmetry_tag sym>
    NodeOutput<sym> get_output(ComplexValue<sym> const& u_pu, ComplexValue<sym> const& bus_injection) const {
        NodeOutput<sym> output{};
        static_cast<BaseOutput&>(output) = base_output(true);
        output.u_pu = cabs(u_pu);
        output.u = u_scale<sym> * u_rated_ * output.u_pu;
        output.u_angle = arg(u_pu);
        output.p = base_power<sym> * real(bus_injection);
        output.q = base_power<sym> * imag(bus_injection);
        return output;
    }

    NodeShortCircuitOutput get_sc_output(ComplexValue<asymmetric_t> const& u_pu) const {
        NodeShortCircuitOutput output{};
        static_cast<BaseOutput&>(output) = base_output(true);
        output.u_pu = cabs(u_pu);
        output.u = u_scale<asymmetric_t> * u_rated_ * output.u_pu;
        output.u_angle = arg(u_pu);

        return output;
    }
    NodeShortCircuitOutput get_sc_output(ComplexValue<symmetric_t> const& u_pu) const {
        // Convert the input positive sequence voltage to phase voltage
        ComplexValue<asymmetric_t> const uabc_pu{u_pu};
        return get_sc_output(uabc_pu);
    }
    template <symmetry_tag sym> NodeOutput<sym> get_null_output() const {
        NodeOutput<sym> output{.u_pu = {}, .u = {}, .u_angle = {}, .p = {}, .q = {}};
        static_cast<BaseOutput&>(output) = base_output(false);
        return output;
    }

    NodeShortCircuitOutput get_null_sc_output() const {
        NodeShortCircuitOutput output{.u_pu = {}, .u = {}, .u_angle = {}};
        static_cast<BaseOutput&>(output) = base_output(false);
        return output;
    }

    constexpr double u_rated() const { return u_rated_; }
    std::optional<DoubleComplex> initial_voltage() const {
        if (std::isnan(u_pu_) && std::isnan(u_angle_)) {
            return std::nullopt;
        }
        if (!std::isfinite(u_pu_) || u_pu_ <= 0.0 || !std::isfinite(u_angle_)) {
            throw InvalidArguments{
                "Node initial voltage requires a finite u_angle and a finite u_pu greater than zero."};
        }
        return std::polar(u_pu_, u_angle_);
    }
    constexpr bool energized(bool is_connected_to_source) const override { return is_connected_to_source; }

  private:
    double u_rated_;
    double u_pu_;
    double u_angle_;
};

} // namespace power_grid_model
