// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "context.hpp"
#include "issues.hpp"
#include "registry.hpp"
#include "rules.hpp"
#include "utils.hpp"

#include "../auxiliary/dataset.hpp"
#include "../auxiliary/meta_data.hpp"
#include "../common/common.hpp"
#include "../common/counting_iterator.hpp"
#include "../common/enum.hpp"
#include "../common/exception.hpp"
#include "../common/typing.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <functional>
#include <ranges>
#include <set>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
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
        assert(ids.size() == narrow_cast<std::size_t>(component_span.size()));
    }
    return ids;
}

template <class InputOrUpdateComponentType, class RuleType>
inline RuleDefinition unary_rule_factory(std::string_view attribute, ValidationDatasetType source,
                                         functor_c auto callable) {
    return {.code = RuleType::code,
            .fields = {attribute},
            .apply = [source, callable](std::string_view component_name, ValidationContext& context, Issues& issues,
                                        Idx scenario_idx) {
                auto const& dataset =
                    source == ValidationDatasetType::input ? context.get_input() : context.get_update();

                dataset.template for_each_component<InputOrUpdateComponentType>(
                    component_name,
                    [&context, &issues, callable, component_name, scenario_idx](auto const& component_span) {
                        std::invoke(callable, context, issues, component_span, component_name, scenario_idx);
                    },
                    source == ValidationDatasetType::input ? ConstDataset::invalid_index : scenario_idx);
            }};
}

constexpr bool is_applicable(ConditionalValidationType condition, ValidationContext const& context) {
    // an unspecified option means "all values are possible", so the condition is applicable
    auto const matches = [](auto const& option, auto expected) { return option.value_or(expected) == expected; };
    auto const& options = context.options;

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
        throw BadInternalEnumValueError{
            "validation::detail::is_applicable(ConditionalValidationType condition, ValidationContext const& context)",
            condition};
    }
}

} // namespace detail

template <auto InputAttribute, class RuleType>
inline RuleDefinition make_unary_rule(std::string_view attribute_name, RuleType rule,
                                      ConditionalValidationType condition = ConditionalValidationType::always) {
    using InputTrait = detail::member_pointer_traits<decltype(InputAttribute)>;
    using InputComponentType = InputTrait::struct_type;
    using InputAttributeType = InputTrait::value_type;

    auto const apply_to_component =
        [attribute_name, rule, condition](ValidationContext const& context, Issues& issues, auto const& component_span,
                                          std::string_view component_name, Idx /*scenario_idx*/) {
            if (!detail::is_applicable(condition, context)) {
                return;
            }

            auto const attribute_span = meta_data::get_attribute_span(component_span, InputAttribute, attribute_name);
            auto const ids = detail::get_ids_span<InputComponentType>(component_span);
            assert(attribute_span.empty() || attribute_span.size() == ids.size());

            auto const always_updated_indices_view =
                context.get_always_updated_indices_view(component_name, attribute_name);

            if (attribute_span.empty() && !ids.empty()) {
                if (std::invoke(rule, meta_data::nan_value<InputAttributeType>())) {
                    std::vector<ID> invalid_ids;
                    if (!always_updated_indices_view.has_value()) {
                        invalid_ids.assign(ids.begin(), ids.end());
                    } else {
                        auto const& indices_to_skip = always_updated_indices_view->base();
                        for (auto const [idx, id] : enumerate(ids)) {
                            if (!indices_to_skip.contains(narrow_cast<Idx>(idx))) {
                                invalid_ids.push_back(id);
                            }
                        }
                    }
                    add_issue(issues, RuleType::code, component_name, attribute_name, std::move(invalid_ids));
                }
                return;
            }

            if (!always_updated_indices_view.has_value()) {
                rules::apply(rule, attribute_span, ids, component_name, attribute_name, issues);
                return;
            }

            auto const& indices_to_skip = always_updated_indices_view->base();
            std::vector<ID> filtered_invalid_ids;
            for (auto const [idx, attribute, id] : std::views::zip(IdxRange{std::ssize(ids)}, attribute_span, ids)) {
                if (!indices_to_skip.contains(idx) && std::invoke(rule, attribute)) {
                    filtered_invalid_ids.push_back(id);
                }
            }
            add_issue(issues, RuleType::code, component_name, attribute_name, std::move(filtered_invalid_ids));
        };

    return detail::unary_rule_factory<InputComponentType, RuleType>(attribute_name, ValidationDatasetType::input,
                                                                    apply_to_component);
}

template <auto UpdateAttribute, class RuleType>
inline RuleDefinition make_update_unary_rule(std::string_view attribute_name, RuleType rule,
                                             ConditionalValidationType condition = ConditionalValidationType::always) {
    using UpdateTrait = detail::member_pointer_traits<decltype(UpdateAttribute)>;
    using UpdateComponentType = UpdateTrait::struct_type;

    auto const apply_to_component = [attribute_name, rule,
                                     condition](ValidationContext& context, Issues& issues, auto const& component_span,
                                                std::string_view component_name, Idx current_scenario) {
        if (!detail::is_applicable(condition, context)) {
            return;
        }
        assert(current_scenario != na_Idx);
        auto& tracker = context.always_updated_indices[component_name][attribute_name];
        // track the last scenario in which this attribute was seen
        // this is so UpdateTracker is only updated once per scenario, per set of rules related to the same attribute
        // if last_scenario == current_scenario, UpdateTracker was already checked by a previous rule
        bool const should_track_updates = !tracker.is_depleted() && tracker.last_scenario != current_scenario;

        // TODO(figueroa1395): handle empty component span appropriately when handling IDs
        if (component_span.empty()) {
            if (should_track_updates) {
                tracker.mark_empty();
            }
            return;
        }

        auto const attribute_span = meta_data::get_attribute_span(component_span, UpdateAttribute, attribute_name);
        // columnar update data not provided. All attribute indices to be checked at the final input sweep
        if (attribute_span.empty()) {
            if (should_track_updates) {
                tracker.mark_empty();
            }
            return;
        }

        auto const& id_map = context.id_to_component_element_map;
        auto const apply_to_ids = [&issues, &id_map, &tracker, &attribute_span, component_name, attribute_name, &rule,
                                   should_track_updates, current_scenario](auto const& ids) {
            assert(!ids.empty()); // empty components are skipped and optional IDs fallback to input IDs
            assert(std::ranges::all_of(ids, [&id_map](ID const id) { return id_map.contains(id); }));
            assert(attribute_span.empty() || attribute_span.size() == ids.size());

            std::unordered_set<Idx> always_updated_indices;
            if (should_track_updates) {
                // the always updated indices can only decrease in size across scenarios
                auto const ids_size = narrow_cast<std::size_t>(ids.size());
                always_updated_indices.reserve(tracker.initialized ? std::min(ids_size, tracker.indices.size())
                                                                   : ids_size);
            }

            std::vector<ID> invalid_ids;
            for (auto const [attribute, id] : std::views::zip(attribute_span, ids)) {
                if (is_nan(attribute)) {
                    continue;
                }
                // partially updated asymmetric attributes keep (unvalidated) input values for some phases
                if (should_track_updates && !any_nan(attribute)) {
                    Idx const element_idx = id_map.at(id).element_idx;
                    // this is the intersection of the always updated indices across scenarios
                    // this ensures that only indices that are updated in all scenarios are considered always updated
                    if (!tracker.initialized || tracker.indices.contains(element_idx)) {
                        always_updated_indices.insert(element_idx);
                    }
                }
                if (std::invoke(rule, attribute)) {
                    invalid_ids.push_back(id);
                }
            }
            if (should_track_updates) {
                // the intersection of the updated indices in the current scenario replaces the previous set
                tracker.indices = std::move(always_updated_indices);
                tracker.initialized = true;
                tracker.last_scenario = current_scenario;
            }

            add_issue(issues, RuleType::code, component_name, attribute_name, std::move(invalid_ids));
        };

        if (auto const update_ids = detail::get_ids_span<UpdateComponentType>(component_span); !update_ids.empty()) {
            return apply_to_ids(update_ids);
        }
        // optional IDs fallback: use the respective input IDs
        return apply_to_ids(meta_data::get_component_ids_view(context.get_input(), component_name));
    };

    return detail::unary_rule_factory<UpdateComponentType, RuleType>(
        attribute_name, ValidationDatasetType::input_with_update, apply_to_component);
}

inline void check_input_ids(ValidationContext& context, Issues& issues) {
    using RuleType = rules::Unique;
    // TODO(figueroa1395): Replace strings as keys in the map, here and elsewhere.
    // evaluate again since this might include a lot of refactoring and this is currently the way in the core.
    using ComponentTypeToBadIDsMap = std::unordered_map<std::string_view, std::set<ID>>;

    auto const& dataset = context.get_input();
    Idx const total_elements = detail::get_total_input_elements(dataset);
    auto& id_to_component_element_map = context.id_to_component_element_map;
    id_to_component_element_map.reserve(narrow_cast<std::size_t>(total_elements));
    ComponentTypeToBadIDsMap component_type_to_bad_ids_map;

    auto const component_names =
        dataset.get_description().component_info | std::views::transform([](meta_data::ComponentInfo const& info) {
            return std::string_view{info.component->name};
        });

    // check each ID for uniqueness within and across components
    // as well as update the global ID to component element map
    for (std::string_view const component_name : component_names) {
        // TODO(figueroa1395): Handle the case where the component has no IDs correctly
        auto const ids = meta_data::get_component_ids_view(dataset, component_name);
        for (auto const [idx, id] : std::views::zip(IdxRange{std::ranges::ssize(ids)}, ids)) {
            auto const [it, inserted] = id_to_component_element_map.try_emplace(
                id, detail::ComponentElement{.component_type = component_name, .element_idx = narrow_cast<Idx>(idx)});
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
