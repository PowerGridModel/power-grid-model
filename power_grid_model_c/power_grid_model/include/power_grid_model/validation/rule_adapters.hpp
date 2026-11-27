// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "context.hpp"
#include "issues.hpp"
#include "registry.hpp"
#include "rules.hpp"
#include "utils.hpp"

#include "power_grid_model/auxiliary/dataset.hpp"
#include "power_grid_model/auxiliary/meta_data.hpp"
#include "power_grid_model/common/common.hpp"
#include "power_grid_model/common/counting_iterator.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <functional>
#include <iterator>
#include <ranges>
#include <set>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace power_grid_model::validation {
namespace detail {

template <class> struct member_pointer_traits;
template <class InputOrUpdateComponentType, class AttributeType>
struct member_pointer_traits<AttributeType InputOrUpdateComponentType::*> {
    using struct_type = InputOrUpdateComponentType;
    using value_type = AttributeType;
};

template <class InputOrUpdateComponentType> inline auto get_ids_span(auto const component_span) {
    auto const ids = meta_data::get_attribute_span(component_span, &InputOrUpdateComponentType::id, "id");
    // TODO(figueroa1395): Handle validation of the absent IDs correctly
    // For now a buffer without IDs will result in an empty span
    if (!ids.empty()) {
        assert(ids.size() == static_cast<std::size_t>(component_span.size()));
    }
    return ids;
}

template <class InputOrUpdateComponentType, class RuleType, class... Args>
inline RuleDefinition unary_rule_factory(std::string_view attribute, ValidationDatasetType source,
                                         functor_c auto callable, Args&&... extra_args) {
    return {
        .code = RuleType::code,
        .fields = {attribute},
        .apply = [source, callable, ... extra_args = std::forward<Args>(extra_args)](
                     std::string_view component_name, ValidationContext& context, Issues& issues, Idx scenario_idx) {
            auto const& dataset = source == ValidationDatasetType::input ? context.get_input() : context.get_update();

            dataset.template for_each_component<InputOrUpdateComponentType>(
                component_name,
                [&context, &issues, callable, component_name, &extra_args...](auto const& component_span) {
                    std::invoke(callable, context, issues, component_span, component_name, extra_args...);
                },
                source == ValidationDatasetType::input ? ConstDataset::invalid_index : scenario_idx);
        }};
}

} // namespace detail

template <auto InputAttribute> inline RuleDefinition make_required_rule(std::string_view attribute_name) {
    using InputTrait = detail::member_pointer_traits<decltype(InputAttribute)>;
    using InputComponentType = typename InputTrait::struct_type;
    using InputAttributeType = typename InputTrait::value_type;

    auto const apply_to_component = [attribute_name](ValidationContext const& /*context*/, Issues& issues,
                                                     auto const& component_span, std::string_view component_name) {
        auto const attribute_span = meta_data::get_attribute_span(component_span, InputAttribute, attribute_name);
        auto const ids = detail::get_ids_span<InputComponentType>(component_span);
        assert(attribute_span.size() == 0 || attribute_span.size() == ids.size());
        if (attribute_span.size() == 0) {
            add_issue(issues, rules::Required::code, component_name, attribute_name, ids);
            return;
        }
        std::vector<ID> invalid_ids;
        for (auto const& [attribute, id] : std::views::zip(attribute_span, ids)) {
            if (is_nan(attribute)) {
                invalid_ids.push_back(id);
            }
        }
        add_issue(issues, rules::Required::code, component_name, attribute_name, std::move(invalid_ids));
    };

    return detail::unary_rule_factory<InputComponentType, decltype(rules::is_required)>(
        attribute_name, ValidationDatasetType::input, apply_to_component);
}

template <auto InputAttribute, class RuleType>
inline RuleDefinition make_unary_rule(std::string_view attribute_name, RuleType rule) {
    using InputTrait = detail::member_pointer_traits<decltype(InputAttribute)>;
    using InputComponentType = typename InputTrait::struct_type;

    auto const apply_to_component = [attribute_name, rule](ValidationContext const& /*context*/, Issues& issues,
                                                           auto const& component_span,
                                                           std::string_view component_name) {
        auto const attribute_span = meta_data::get_attribute_span(component_span, InputAttribute, attribute_name);
        if (attribute_span.size() == 0) {
            return;
        }
        auto const ids = detail::get_ids_span<InputComponentType>(component_span);
        assert(attribute_span.size() == ids.size());
        std::vector<ID> invalid_ids;
        for (auto const& [attribute, id] : std::views::zip(attribute_span, ids)) {
            if (std::invoke(rule, attribute)) {
                invalid_ids.push_back(id);
            }
        }
        add_issue(issues, rule.code, component_name, attribute_name, std::move(invalid_ids));
    };

    return detail::unary_rule_factory<InputComponentType, RuleType>(attribute_name, ValidationDatasetType::input,
                                                                    apply_to_component);
}

template <auto UpdateAttribute, class RuleType>
inline RuleDefinition make_update_unary_rule(std::string_view attribute_name, RuleType rule,
                                             ValidationDatasetType source = ValidationDatasetType::input_with_update) {
    using UpdateTrait = detail::member_pointer_traits<decltype(UpdateAttribute)>;
    using UpdateComponentType = typename UpdateTrait::struct_type;

    auto const apply_to_component = [attribute_name, rule](ValidationContext& context, Issues& issues,
                                                           auto const& component_span,
                                                           std::string_view component_name) {
        auto const attribute_span = meta_data::get_attribute_span(component_span, UpdateAttribute, attribute_name);
        auto& id_map = context.id_to_component_element_map;

        auto const apply_to_ids = [&context, &issues, &id_map, &attribute_span, component_name, attribute_name,
                                   &rule](auto const& ids) {
            assert(!ids.empty()); // empty components are skipped and optional IDs fallback to input IDs
            assert(std::ranges::all_of(ids, [&id_map](ID const id) { return id_map.contains(id); }));
            assert(attribute_span.size() == 0 || attribute_span.size() == ids.size());

            auto& input_sweep_indices = context.component_to_attribute_to_idx_map[component_name][attribute_name];
            // Columnar update data not provided. Defer all its ids to input sweep.
            if (attribute_span.size() == 0 && ids.size() > 0) {
                // "flag" for input sweep
                for (auto const id : ids) {
                    input_sweep_indices.insert(id_map[id].element_idx);
                }
                return;
            }
            std::vector<ID> invalid_ids;
            for (auto const [attribute, id] : std::views::zip(attribute_span, ids)) {
                if (is_nan(attribute)) {
                    input_sweep_indices.insert(id_map[id].element_idx);
                } else if (std::invoke(rule, attribute)) {
                    invalid_ids.push_back(id);
                }
            }
            add_issue(issues, RuleType::code, component_name, attribute_name, std::move(invalid_ids));
        };

        if (auto const update_ids = detail::get_ids_span<UpdateComponentType>(component_span); !update_ids.empty()) {
            return apply_to_ids(update_ids);
        }
        // optional IDs fallback: use the respective input IDs
        apply_to_ids(meta_data::get_component_ids_view(context.get_input(), component_name));
    };

    return detail::unary_rule_factory<UpdateComponentType, RuleType>(attribute_name, source, apply_to_component);
}

inline void check_input_ids(ValidationContext& context, Issues& issues) {
    using RuleType = rules::Unique;
    // TODO(figueroa1395): Replace strings as keys in the map, here and elsewhere
    using ComponentTypeToBadIDsMap = std::unordered_map<std::string_view, std::set<ID>>;

    auto const& dataset = context.get_input();
    Idx const total_elements = detail::get_total_input_elements(dataset);
    auto& id_to_component_element_map = context.id_to_component_element_map;
    id_to_component_element_map.reserve(total_elements);
    ComponentTypeToBadIDsMap component_type_to_bad_ids_map;

    auto const component_names =
        dataset.get_description().component_info | std::views::transform([](meta_data::ComponentInfo const& info) {
            return std::string_view{info.component->name};
        });

    // check each ID for uniqueness within and accross components
    // as well as update the global ID to component element map
    for (std::string_view const component_name : component_names) {
        // TODO(figueroa1395): Handle the case where the component has no IDs correctly
        auto const ids = meta_data::get_component_ids_view(dataset, component_name);
        for (auto const [idx, id] : std::views::zip(IdxRange{std::ssize(ids)}, ids)) {
            auto const [it, inserted] = id_to_component_element_map.try_emplace(
                id, detail::ComponentElement{.component_type = component_name, .element_idx = idx});
            if (std::invoke(RuleType{}, inserted)) {
                component_type_to_bad_ids_map[it->second.component_type].insert(id);
                component_type_to_bad_ids_map[component_name].insert(id);
            }
        }
    }

    // report issues for each component if there are any bad IDs
    for (std::string_view const component_name : component_names) {
        if (auto const it = component_type_to_bad_ids_map.find(component_name);
            it != component_type_to_bad_ids_map.end()) {
            add_issue(issues, RuleType::code, component_name, "id",
                      std::vector<ID>(it->second.begin(), it->second.end()));
        }
    }
}

} // namespace power_grid_model::validation
