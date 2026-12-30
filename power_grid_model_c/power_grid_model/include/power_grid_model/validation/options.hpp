// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../common/enum.hpp"

#include <cstdint>
#include <optional>

namespace power_grid_model::validation {

enum class ConditionalValidationType : std::uint8_t {
    always,
    only_asymmetric,
    only_power_flow,
    only_state_estimation,
    only_short_circuit
};

struct DataValidatorOptions {
    std::optional<CalculationType> calculation_type{std::nullopt};
    std::optional<CalculationSymmetry> calculation_symmetry{std::nullopt};
};

} // namespace power_grid_model::validation
