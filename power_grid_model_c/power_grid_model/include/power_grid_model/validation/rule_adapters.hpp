// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "context.hpp"
#include "fields.hpp"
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
#include <array>
#include <cassert>
#include <cstddef>
#include <functional>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace power_grid_model::validation {

namespace detail {

template <class RuleOrFactory, class... ValueTypes>
concept input_rule_factory_c =
    std::invocable<RuleOrFactory const&, ValidationContext const&> &&
    rules::rule_c<std::remove_cvref_t<std::invoke_result_t<RuleOrFactory const&, ValidationContext const&>>,
                  ValueTypes...>;

template <class RuleOrFactory, class... ValueTypes> struct InputRuleType {
    using type = std::remove_cvref_t<RuleOrFactory>;
};

template <class RuleOrFactory, class... ValueTypes>
    requires input_rule_factory_c<RuleOrFactory, ValueTypes...>
struct InputRuleType<RuleOrFactory, ValueTypes...> {
    using type = std::remove_cvref_t<std::invoke_result_t<RuleOrFactory const&, ValidationContext const&>>;
};

template <class Value> inline Value apply_update(Value const& input_value, Value const& update_value) {
    if constexpr (std::same_as<Value, RealValue<asymmetric_t>>) {
        Value result{update_value};
        for (Idx phase{}; phase != 3; ++phase) {
            if (is_nan(result(phase))) {
                result(phase) = input_value(phase);
            }
        }
        return result;
    } else {
        return input_value;
    }
}

template <class FieldsTuple, std::size_t... indices>
inline auto get_attribute_views(ConstDataset const& dataset, std::string_view component_name, FieldsTuple const& fields,
                                Idx scenario, std::index_sequence<indices...> /*unused*/) {
    std::array<meta_data::ConstAttributeView, sizeof...(indices)> result;
    (
        [&] {
            auto const& field = std::get<indices>(fields);
            if (std::string_view{dataset.dataset().name} == "update" && dataset.contains_component(component_name) &&
                !dataset.dataset().get_component(component_name).has_attribute(field.name)) {
                return;
            }
            auto& attribute = result[indices];
            attribute = meta_data::get_attribute_view(dataset, component_name, field.name, scenario);
            attribute.template check_type<typename std::tuple_element_t<indices, FieldsTuple>::value_type>();
        }(),
        ...);
    return result;
}

template <class FieldsTuple>
inline auto get_attribute_views(ConstDataset const& dataset, std::string_view component_name, FieldsTuple const& fields,
                                Idx scenario) {
    return get_attribute_views(dataset, component_name, fields, scenario,
                               std::make_index_sequence<std::tuple_size_v<FieldsTuple>>{});
}

template <class FieldsTuple, std::size_t... indices>
inline std::vector<std::string_view> get_field_names(FieldsTuple const& fields,
                                                     std::index_sequence<indices...> /*unused*/) {
    return {std::get<indices>(fields).name...};
}

template <class FieldsTuple> inline std::vector<std::string_view> get_field_names(FieldsTuple const& fields) {
    return get_field_names(fields, std::make_index_sequence<std::tuple_size_v<FieldsTuple>>{});
}

template <class Value>
inline Value get_attribute_value(meta_data::ConstAttributeView const& attribute, std::size_t row) {
    if (attribute.empty()) {
        return meta_data::nan_value<Value>();
    }
    return attribute.template get_value_unchecked<Value>(row);
}

template <class Value> inline bool has_missing_value(Value const& value) {
    if constexpr (std::same_as<Value, RealValue<asymmetric_t>>) {
        return value.isNaN().any();
    } else {
        return is_nan(value);
    }
}

template <class Value>
inline Value get_effective_attribute_value(meta_data::ConstAttributeView const& input_attribute,
                                           meta_data::ConstAttributeView const& update_attribute, std::size_t input_row,
                                           std::size_t update_row) {
    auto const update_value = get_attribute_value<Value>(update_attribute, update_row);
    if (!has_missing_value(update_value)) {
        return update_value;
    }
    return apply_update(get_attribute_value<Value>(input_attribute, input_row), update_value);
}

template <class RuleType, class FieldsTuple, std::size_t field_count, class Ids, std::size_t... indices>
inline std::vector<ID> find_invalid_ids(std::array<meta_data::ConstAttributeView, field_count> const& attributes,
                                        Ids const& ids, FieldsTuple const& /*unused*/, RuleType const& rule,
                                        std::index_sequence<indices...> /*unused*/) {
    if (std::ranges::any_of(attributes, &meta_data::ConstAttributeView::empty)) {
        if constexpr (RuleType::code == RuleCode::missing_value) {
            return ids | std::ranges::to<std::vector<ID>>();
        } else {
            return {};
        }
    }

    std::vector<ID> invalid_ids;
    for (std::size_t row{}; row != ids.size(); ++row) {
        if (std::invoke(
                rule,
                attributes[indices]
                    .template get_value_unchecked<typename std::tuple_element_t<indices, FieldsTuple>::value_type>(
                        row)...)) {
            invalid_ids.push_back(ids[row]);
        }
    }
    return invalid_ids;
}

template <class FieldsTuple, std::size_t field_count, std::size_t... indices>
inline bool update_row_has_value(std::array<meta_data::ConstAttributeView, field_count> const& update_attributes,
                                 FieldsTuple const& /*unused*/, std::size_t update_row,
                                 std::index_sequence<indices...> /*unused*/) {
    return (!is_nan(get_attribute_value<typename std::tuple_element_t<indices, FieldsTuple>::value_type>(
                update_attributes[indices], update_row)) ||
            ...);
}

template <class RuleType, class FieldsTuple, std::size_t field_count, std::size_t... indices>
inline bool update_rule_matches(std::array<meta_data::ConstAttributeView, field_count> const& input_attributes,
                                std::array<meta_data::ConstAttributeView, field_count> const& update_attributes,
                                FieldsTuple const& /*unused*/, RuleType const& rule, std::size_t input_row,
                                std::size_t update_row, std::index_sequence<indices...> /*unused*/) {
    auto const effective_values =
        std::tuple{get_effective_attribute_value<typename std::tuple_element_t<indices, FieldsTuple>::value_type>(
            input_attributes[indices], update_attributes[indices], input_row, update_row)...};
    bool const has_missing_effective_value =
        std::apply([](auto const&... values) { return (has_missing_value(values) || ...); }, effective_values);
    if (has_missing_effective_value && RuleType::code != RuleCode::pq_sigma_pair) {
        return false;
    }
    return std::apply(rule, effective_values);
}

template <std::size_t field_count>
inline std::size_t get_attribute_row_count(std::array<meta_data::ConstAttributeView, field_count> const& attributes) {
    return narrow_cast<std::size_t>(
        std::ranges::max(attributes | std::views::transform([](auto const& attribute) { return attribute.size; })));
}

struct UpdateTarget {
    std::size_t input_row;
    ID id;
};

template <class InputIds, class UpdateIds>
inline std::optional<UpdateTarget> get_update_target(ValidationContext const& context, std::string_view component_name,
                                                     InputIds const& input_ids, UpdateIds const& update_ids,
                                                     std::size_t update_row, bool has_explicit_ids) {
    if (!has_explicit_ids) {
        return UpdateTarget{.input_row = update_row, .id = input_ids[update_row]};
    }

    ID const id = update_ids[update_row];
    if (is_nan(id)) {
        return std::nullopt;
    }
    auto const found = context.id_to_component_element_map.find(id);
    if (found == context.id_to_component_element_map.end() || found->second.component_type != component_name) {
        return std::nullopt;
    }
    std::size_t const input_row = narrow_cast<std::size_t>(found->second.element_idx);
    assert(input_row < input_ids.size());
    return UpdateTarget{.input_row = input_row, .id = id};
}

template <class FieldsTuple, class RuleType>
inline std::vector<ID> find_invalid_update_ids(ValidationContext const& context, std::string_view component_name,
                                               FieldsTuple const& fields, RuleType const& rule, Idx scenario_idx) {
    constexpr auto field_count = std::tuple_size_v<FieldsTuple>;
    constexpr auto indices = std::make_index_sequence<field_count>{};

    auto const input_ids = meta_data::get_component_ids_view(context.get_input(), component_name);
    if (input_ids.empty()) {
        return {};
    }
    auto const input_attributes =
        get_attribute_views(context.get_input(), component_name, fields, ConstDataset::invalid_index);
    auto const update_attributes = get_attribute_views(context.get_update(), component_name, fields, scenario_idx);
    if (std::ranges::all_of(update_attributes, &meta_data::ConstAttributeView::empty)) {
        return {};
    }

    auto const update_ids = meta_data::get_component_ids_view(context.get_update(), component_name, scenario_idx);
    bool const has_explicit_ids =
        !update_ids.empty() && !std::ranges::all_of(update_ids, [](ID id) { return is_nan(id); });
    std::size_t const update_row_count = get_attribute_row_count(update_attributes);
    if (!has_explicit_ids && update_row_count != input_ids.size()) {
        return {};
    }

    std::vector<ID> invalid_ids;
    for (std::size_t update_row{}; update_row != update_row_count; ++update_row) {
        if (!update_row_has_value(update_attributes, fields, update_row, indices)) {
            continue;
        }
        auto const target =
            get_update_target(context, component_name, input_ids, update_ids, update_row, has_explicit_ids);
        if (!target) {
            continue;
        }
        if (update_rule_matches(input_attributes, update_attributes, fields, rule, target->input_row, update_row,
                                indices)) {
            invalid_ids.push_back(target->id);
        }
    }
    return invalid_ids;
}

template <class... ValueTypes, class RuleOrFactory>
inline auto get_input_rule(RuleOrFactory const& rule_or_factory, ValidationContext const& context) {
    if constexpr (input_rule_factory_c<RuleOrFactory, ValueTypes...>) {
        return std::invoke(rule_or_factory, context);
    } else {
        return rule_or_factory;
    }
}

} // namespace detail

template <class... Values, class RuleOrFactory>
inline RuleDefinition make_input_rule(std::tuple<TypedField<Values>...> fields, RuleOrFactory rule_or_factory,
                                      ConditionalValidationType condition = ConditionalValidationType::always) {
    using FieldsTuple = decltype(fields);
    using RuleType = detail::InputRuleType<RuleOrFactory, Values...>::type;
    constexpr std::size_t field_count = std::tuple_size_v<FieldsTuple>;
    static_assert(field_count >= 1, "At least one field is required.");
    static_assert(rules::rule_c<RuleType, Values...>, "Validation rule must support the typed fields.");
    return {
        .code = RuleType::code,
        .fields = detail::get_field_names(fields),
        .apply =
            [fields, rule_or_factory](std::string_view component_name, ValidationContext const& context, Issues& issues,
                                      Idx /*scenario_idx*/) {
                auto const ids = meta_data::get_component_ids_view(context.get_input(), component_name);
                auto const attributes = detail::get_attribute_views(context.get_input(), component_name, fields,
                                                                    ConstDataset::invalid_index);
                constexpr auto indices = std::make_index_sequence<field_count>{};
                auto const rule = detail::get_input_rule<Values...>(rule_or_factory, context);
                auto invalid_ids =
                    detail::find_invalid_ids<RuleType, FieldsTuple>(attributes, ids, fields, rule, indices);
                add_issue(issues, RuleType::code, component_name, detail::get_field_names(fields),
                          std::move(invalid_ids));
            },
        .condition = condition,
    };
}

template <class Value, class RuleOrFactory>
inline RuleDefinition make_input_rule(TypedField<Value> field, RuleOrFactory rule_or_factory,
                                      ConditionalValidationType condition = ConditionalValidationType::always) {
    return make_input_rule(std::tuple{field}, std::move(rule_or_factory), condition);
}

template <class... Values, class RuleType>
inline RuleDefinition make_update_rule(std::tuple<TypedField<Values>...> fields, RuleType rule,
                                       ConditionalValidationType condition = ConditionalValidationType::always) {
    using FieldsTuple = decltype(fields);
    constexpr std::size_t field_count = std::tuple_size_v<FieldsTuple>;
    static_assert(field_count >= 1, "At least one field is required.");
    static_assert(rules::rule_c<RuleType, Values...>, "Validation rule must support the typed fields.");
    static_assert(RuleType::code != RuleCode::missing_value,
                  "Missing-value rules apply to input validation, not update validation.");
    return {
        .code = RuleType::code,
        .fields = detail::get_field_names(fields),
        .apply =
            [fields, rule](std::string_view component_name, ValidationContext const& context, Issues& issues,
                           Idx scenario_idx) {
                auto invalid_ids = detail::find_invalid_update_ids(context, component_name, fields, rule, scenario_idx);
                add_issue(issues, RuleType::code, component_name, detail::get_field_names(fields),
                          std::move(invalid_ids));
            },
        .condition = condition,
    };
}

template <class Value, class RuleType>
inline RuleDefinition make_update_rule(TypedField<Value> field, RuleType rule,
                                       ConditionalValidationType condition = ConditionalValidationType::always) {
    return make_update_rule(std::tuple{field}, std::move(rule), condition);
}

inline RuleDefinition make_valid_id_rule(TypedField<ID> field, std::span<std::string_view const> ref_components) {
    return make_input_rule(std::tuple{field}, [ref_components](ValidationContext const& context) {
        return rules::ValidId{.id_to_component_element_map = context.id_to_component_element_map,
                              .ref_components = ref_components};
    });
}

inline RuleDefinition
make_update_valid_id_rule(TypedField<ID> field, std::span<std::string_view const> ref_components,
                          ConditionalValidationType condition = ConditionalValidationType::always) {
    return {.code = RuleCode::invalid_id,
            .fields = {field.name},
            .apply =
                [field, ref_components](std::string_view component_name, ValidationContext const& context,
                                        Issues& issues, Idx scenario_idx) {
                    rules::ValidId const rule{.id_to_component_element_map = context.id_to_component_element_map,
                                              .ref_components = ref_components};
                    auto invalid_ids =
                        detail::find_invalid_update_ids(context, component_name, std::tuple{field}, rule, scenario_idx);
                    add_issue(issues, RuleCode::invalid_id, component_name, field.name, std::move(invalid_ids));
                },
            .condition = condition};
}

inline RuleDefinition make_voltage_regulator_target_const_pq_rule(TypedField<ID> field) {
    return make_input_rule(std::tuple{field}, [](ValidationContext const& context) {
        std::array<meta_data::ConstAttributeView, rules::ReferencedLoadGenType::component_types.size()> type_attributes;
        for (auto const [attribute, component] :
             std::views::zip(type_attributes, rules::ReferencedLoadGenType::component_types)) {
            attribute = meta_data::get_attribute_view(context.get_input(), component, "type");
            attribute.template check_type<LoadGenType>();
        }
        return rules::ReferencedLoadGenType{.id_to_component_element_map = &context.id_to_component_element_map,
                                            .type_attributes = type_attributes};
    });
}

template <class FilterType>
inline RuleDefinition
make_filtered_valid_id_rule(TypedField<ID> field, TypedField<FilterType> filter_field,
                            typename rules::FilteredValidId<FilterType>::FilterTable filter_to_ref_components) {
    return make_input_rule(std::tuple{field, filter_field}, [filter_to_ref_components](
                                                                ValidationContext const& context) {
        return rules::FilteredValidId<FilterType>{.id_to_component_element_map = context.id_to_component_element_map,
                                                  .filter_to_ref_components = filter_to_ref_components};
    });
}

inline RuleDefinition make_unique_field_rule(TypedField<ID> field) {
    return {
        .code = RuleCode::not_unique,
        .fields = {field.name},
        .apply =
            [field](std::string_view component_name, ValidationContext const& context, Issues& issues, Idx) {
                auto const ids = meta_data::get_component_ids_view(context.get_input(), component_name);
                auto const values =
                    meta_data::get_attribute_view(context.get_input(), component_name, field.name).template as<ID>();
                if (values.size() != ids.size()) {
                    return;
                }

                std::unordered_map<ID, std::size_t> counts;
                for (ID const value : values) {
                    ++counts[value];
                }
                std::vector<ID> invalid_ids;
                for (std::size_t row{}; row != values.size(); ++row) {
                    if (counts.at(values[row]) > 1) {
                        invalid_ids.push_back(ids[row]);
                    }
                }
                add_issue(issues, RuleCode::not_unique, component_name, field.name, std::move(invalid_ids));
            },
        .condition = ConditionalValidationType::always,
    };
}

inline void check_input_ids(ValidationContext& context, Issues& issues) {
    using ComponentTypeToBadIDsMap = std::unordered_map<std::string_view, std::set<ID>>;

    auto const& dataset = context.get_input();
    Idx const total_elements = detail::get_total_input_elements(dataset);
    auto& id_to_component_element_map = context.id_to_component_element_map;
    id_to_component_element_map.reserve(narrow_cast<std::size_t>(total_elements));
    ComponentTypeToBadIDsMap component_type_to_missing_ids_map;
    ComponentTypeToBadIDsMap component_type_to_bad_ids_map;

    auto const component_names =
        dataset.get_description().component_info | std::views::transform([](meta_data::ComponentInfo const& info) {
            return std::string_view{info.component->name};
        });

    // check each ID for uniqueness within and across components
    // as well as update the global ID to component element map
    for (std::string_view const component_name : component_names) {
        auto const ids = meta_data::get_component_ids_view(dataset, component_name);
        for (auto const [idx, id] : std::views::zip(IdxRange{std::ranges::ssize(ids)}, ids)) {
            if (is_nan(id)) {
                component_type_to_missing_ids_map[component_name].insert(id);
                continue;
            }
            auto const [it, inserted] = id_to_component_element_map.try_emplace(
                id, detail::ComponentElement{.component_type = component_name, .element_idx = idx});
            if (!inserted) {
                component_type_to_bad_ids_map[it->second.component_type].insert(id);
                component_type_to_bad_ids_map[component_name].insert(id);
            }
        }
    }

    // report issues for each component if there are any bad IDs
    for (std::string_view const component_name : component_names) {
        if (auto const it = component_type_to_missing_ids_map.find(component_name);
            it != component_type_to_missing_ids_map.end()) {
            add_issue(issues, RuleCode::missing_value, component_name, "id",
                      std::vector<ID>(it->second.begin(), it->second.end()));
        }
        if (auto const it = component_type_to_bad_ids_map.find(component_name);
            it != component_type_to_bad_ids_map.end()) {
            add_issue(issues, RuleCode::not_unique, component_name, "id",
                      std::vector<ID>(it->second.begin(), it->second.end()));
        }
    }
}

} // namespace power_grid_model::validation
