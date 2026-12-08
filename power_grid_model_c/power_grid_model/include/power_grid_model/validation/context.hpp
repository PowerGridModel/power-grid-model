// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "options.hpp"

#include "../auxiliary/dataset.hpp"
#include "../common/common.hpp"

#include <cassert>
#include <cstdint>
#include <functional>
#include <optional>
#include <ranges>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace power_grid_model::validation {
namespace detail {
struct ComponentElement {
    std::string_view component_type;
    Idx element_idx;
};

// keeps track of the indices that are always updated across all scenarios for a component attribute
struct UpdateTracker {
    bool initialized{false};
    Idx last_scenario{na_Idx};
    // TODO(figueroa1395): consider optimizing by replacing by a sparse vector representation (similar to idx_ptr in the
    // core) currently it's very efficient for sparse updates, but not great for dense updates this is to be done after
    // logic and tests are set
    std::unordered_set<Idx> indices{};

    // if initialized and indices are empty, no indices are updated across all scenarios
    // if an index is absent in one scenario, then it can never be considered always updated
    [[nodiscard]] bool is_depleted() const noexcept { return initialized && indices.empty(); }

    void mark_empty() noexcept {
        initialized = true;
        indices.clear();
    }
};
} // namespace detail

enum class ValidationDatasetType : std::uint8_t { input, input_with_update };
enum class ConditionalValidationType : std::uint8_t {
    always,
    only_asymmetric,
    only_power_flow,
    only_state_estimation,
    only_short_circuit
};

using IDToComponentElementMap = std::unordered_map<ID, detail::ComponentElement>;
using ComponentToAttributeToIdxsMap =
    std::unordered_map<std::string_view, std::unordered_map<std::string_view, detail::UpdateTracker>>;

struct ValidationContext {
    std::reference_wrapper<ConstDataset const> input;
    std::optional<std::reference_wrapper<ConstDataset const>> update{}; // default is std::nullopt
    DataValidatorOptions options{};

    IDToComponentElementMap id_to_component_element_map{};
    ComponentToAttributeToIdxsMap always_updated_indices{};

    ConstDataset const& get_input() const { return input.get(); }
    ConstDataset const& get_update() const {
        assert(update.has_value());
        return update->get();
    }

    auto get_always_updated_indices_view(std::string_view component_name, std::string_view attribute_name) const
        -> std::optional<std::ranges::ref_view<std::unordered_set<Idx> const>> {
        auto const component_it = always_updated_indices.find(component_name);
        if (component_it == always_updated_indices.end()) {
            return std::nullopt;
        }
        auto const attribute_it = component_it->second.find(attribute_name);
        if (attribute_it == component_it->second.end() || attribute_it->second.indices.empty()) {
            return std::nullopt;
        }
        return {std::views::all(std::as_const(attribute_it->second.indices))};
    }
};

} // namespace power_grid_model::validation
