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
#include "../common/common.hpp"
#include "../common/enum.hpp"
#endif

namespace power_grid_model {

class Sensor : public Base {
  public:
    static constexpr char const* name = "sensor";
    using InputType = SensorInput;
    using ShortCircuitOutputType = SensorShortCircuitOutput;

    inline ID measured_object() const { return measured_object_; };

    // sensor always energized
    inline bool energized(bool /* is_connected_to_source */) const final { return true; }
    inline ComponentType math_model_type() const final { return ComponentType::sensor; }

  protected:
    // constructor
    explicit inline Sensor(SensorInput const& sensor_input)
        : Base{sensor_input}, measured_object_{sensor_input.measured_object} {}
    inline Sensor(Sensor const&) = default;
    inline Sensor(Sensor&&) = default;
    inline Sensor& operator=(Sensor const&) = default;
    inline Sensor& operator=(Sensor&&) = default;

  public:
    inline ~Sensor() override = default;

  private:
    ID measured_object_;
};

} // namespace power_grid_model
