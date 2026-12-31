// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../common/three_phase_tensor.hpp"

#include <optional>
#include <variant>
#include <vector>

namespace power_grid_model {

struct PowerFlowWarmStart {
    std::variant<std::monostate, std::vector<std::optional<ComplexValue<symmetric_t>>>,
                 std::vector<std::optional<ComplexValue<asymmetric_t>>>>
        voltage;
};

} // namespace power_grid_model
