// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "options.hpp"

#include "../auxiliary/dataset.hpp"
#include "../common/common.hpp"
#include "../common/exception.hpp"

#include <cassert>
#include <functional>
#include <optional>
#include <string_view>
#include <unordered_map>

namespace power_grid_model::validation {
namespace detail {
struct ComponentElement {
    std::string_view component_type;
    Idx element_idx;
};
} // namespace detail

using IDToComponentElementMap = std::unordered_map<ID, detail::ComponentElement>;

struct ValidationContext {
    std::reference_wrapper<ConstDataset const> input;
    std::optional<std::reference_wrapper<ConstDataset const>> update{}; // default is std::nullopt
    DataValidatorOptions options{};

    IDToComponentElementMap id_to_component_element_map{};

    ConstDataset const& get_input() const { return input.get(); }
    ConstDataset const& get_update() const {
        assert(update.has_value());
        return update->get();
    }

    constexpr bool is_applicable(ConditionalValidationType condition) const {
        auto const matches = [](auto const& option, auto expected) { return option.value_or(expected) == expected; };

        switch (condition) {
            using enum ConditionalValidationType;
            using enum CalculationSymmetry;
            using enum CalculationType;
        case always:
            return true;
        case only_asymmetric:
            return matches(options.calculation_symmetry, asymmetric);
        case only_power_flow:
            return matches(options.calculation_type, power_flow);
        case only_state_estimation:
            return matches(options.calculation_type, state_estimation);
        case only_short_circuit:
            return matches(options.calculation_type, short_circuit);
        default:
            throw BadInternalEnumValueError{"ValidationContext::is_applicable", condition};
        }
    }
};

} // namespace power_grid_model::validation
