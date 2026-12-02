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
#include "power_grid_model/common/common.hpp"
#include "power_grid_model/common/enum.hpp"
#include <cassert>
#include <concepts>
#endif

namespace power_grid_model {

class Regulator : public Base {
  public:
    using InputType = RegulatorInput;
    using ShortCircuitOutputType = RegulatorShortCircuitOutput;
    static constexpr char const* name = "regulator";

    inline ID regulated_object() const { return regulated_object_; };
    inline ComponentType regulated_object_type() const { return regulated_object_type_; };

    // regulator always energized
    inline bool energized(bool /* is_connected_to_source */) const final { return true; }
    inline ComponentType math_model_type() const final { return ComponentType::regulator; }
    inline bool status() const { return status_; }

    inline void set_status(IntS status) { update_bool(status, status_); }

    inline auto inverse(std::convertible_to<RegulatorUpdate> auto update_data) const {
        assert(update_data.id == this->id() || is_nan(update_data.id));
        set_if_not_nan(update_data.status, status_to_int(status_));
        return update_data;
    }

  protected:
    // constructor
    explicit inline Regulator(RegulatorInput const& regulator_input, ComponentType regulated_object_type)
        : Base{regulator_input},
          regulated_object_{regulator_input.regulated_object},
          regulated_object_type_{regulated_object_type},
          status_{regulator_input.status != 0} {}

    inline Regulator(Regulator const&) = default;
    inline Regulator(Regulator&&) = default;
    inline Regulator& operator=(Regulator const&) = default;
    inline Regulator& operator=(Regulator&&) = default;

  public:
    inline ~Regulator() override = default;

  private:
    ID regulated_object_;
    ComponentType regulated_object_type_;
    bool status_;
};

} // namespace power_grid_model
