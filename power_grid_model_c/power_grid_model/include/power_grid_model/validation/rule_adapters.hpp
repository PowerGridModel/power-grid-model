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
#include <array>
#include <cassert>
#include <cstddef>
#include <format>
#include <functional>
#include <ranges>
#include <set>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace power_grid_model::validation {

template <class Value> struct TypedField {
    using value_type = Value;
    std::string_view name;

    static constexpr CType ctype = meta_data::ctype_v<Value>;
};

template <class Value> constexpr TypedField<Value> typed_field(std::string_view name) { return {.name = name}; }

namespace detail {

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

template <class Value> inline Value apply_update(Value const& input_value, Value const& update_value) {
    if constexpr (std::same_as<Value, RealValue<asymmetric_t>>) {
        Value result{input_value};
        for (Idx phase{}; phase != 3; ++phase) {
            if (!is_nan(update_value(phase))) {
                result(phase) = update_value(phase);
            }
        }
        return result;
    } else {
        return is_nan(update_value) ? input_value : update_value;
    }
}

template <class FieldsTuple, std::size_t... indices>
inline auto get_attribute_views(ConstDataset const& dataset, std::string_view component_name, FieldsTuple const& fields,
                                Idx scenario, std::index_sequence<indices...>) {
    std::array<meta_data::ConstAttributeView, sizeof...(indices)> result;
    (
        [&] {
            auto const& field = std::get<indices>(fields);
            auto& attribute = result[indices];
            attribute = meta_data::get_attribute_view(dataset, component_name, field.name, scenario);
            [[maybe_unused]] auto const values =
                attribute.template as<typename std::tuple_element_t<indices, FieldsTuple>::value_type>();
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

template <class Value>
inline meta_data::ConstAttributeView get_typed_attribute_view(ConstDataset const& dataset,
                                                              std::string_view component_name,
                                                              std::string_view field_name, Idx scenario) {
    auto const attribute = meta_data::get_attribute_view(dataset, component_name, field_name, scenario);
    [[maybe_unused]] auto const values = attribute.template as<Value>();
    return attribute;
}

template <class FieldsTuple, std::size_t... indices>
inline std::vector<std::string_view> get_field_names(FieldsTuple const& fields, std::index_sequence<indices...>) {
    return {std::get<indices>(fields).name...};
}

template <class FieldsTuple> inline std::vector<std::string_view> get_field_names(FieldsTuple const& fields) {
    return get_field_names(fields, std::make_index_sequence<std::tuple_size_v<FieldsTuple>>{});
}

template <class RuleType, class FieldsTuple, std::size_t... indices>
inline constexpr bool rule_supports_fields(std::index_sequence<indices...>) {
    return requires(RuleType const& rule) {
        {
            std::invoke(rule, typename std::tuple_element_t<indices, FieldsTuple>::value_type{}...)
        } -> std::convertible_to<bool>;
    };
}

template <class Value>
inline Value get_attribute_value(meta_data::ConstAttributeView const& attribute, std::size_t row) {
    if (attribute.size == 0) {
        return meta_data::nan_value<Value>();
    }
    assert(row < narrow_cast<std::size_t>(attribute.size));
    return *reinterpret_cast<Value const*>(attribute.first + narrow_cast<Idx>(row) * attribute.stride);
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
                                        Ids const& ids, FieldsTuple const&, RuleType const& rule,
                                        std::index_sequence<indices...>) {
    std::vector<ID> invalid_ids;
    for (std::size_t row{}; row != ids.size(); ++row) {
        if (std::invoke(rule, get_attribute_value<typename std::tuple_element_t<indices, FieldsTuple>::value_type>(
                                  attributes[indices], row)...)) {
            invalid_ids.push_back(ids[row]);
        }
    }
    return invalid_ids;
}

template <class FieldsTuple, std::size_t field_count, std::size_t... indices>
inline auto materialize_effective_values(std::array<meta_data::ConstAttributeView, field_count> const& input_attributes,
                                         FieldsTuple const&, std::size_t row_count, std::index_sequence<indices...>) {
    auto const materialize = [row_count]<class Value>(meta_data::ConstAttributeView const& attribute) {
        std::vector<Value> values;
        values.reserve(row_count);
        for (std::size_t row{}; row != row_count; ++row) {
            values.push_back(get_attribute_value<Value>(attribute, row));
        }
        return values;
    };
    return std::tuple{materialize.template operator()<typename std::tuple_element_t<indices, FieldsTuple>::value_type>(
        input_attributes[indices])...};
}

template <class FieldsTuple, std::size_t field_count>
inline auto get_effective_values(std::array<meta_data::ConstAttributeView, field_count> const& input_attributes,
                                 std::array<meta_data::ConstAttributeView, field_count> const& update_attributes,
                                 FieldsTuple const& fields, std::vector<ID> const& input_ids,
                                 meta_data::ConstAttributeView const& update_ids_view) {
    constexpr auto indices = std::make_index_sequence<field_count>{};
    auto result = materialize_effective_values(input_attributes, fields, input_ids.size(), indices);
    if (std::ranges::all_of(update_attributes, [](auto const& attribute) { return attribute.size == 0; })) {
        return result;
    }

    auto const update_ids = update_ids_view.as<ID>();
    bool const has_explicit_ids =
        !update_ids.empty() && !std::ranges::all_of(update_ids, [](ID id) { return is_nan(id); });

    std::size_t update_count = narrow_cast<std::size_t>(update_ids.size());
    for (auto const& attribute : update_attributes) {
        if (attribute.size == 0) {
            continue;
        }
        if (update_count == 0) {
            update_count = narrow_cast<std::size_t>(attribute.size);
        }
        assert(narrow_cast<std::size_t>(attribute.size) == update_count);
    }
    if (!has_explicit_ids && update_count != input_ids.size()) {
        throw DatasetError{std::format("Update data without explicit IDs has {} rows, but input data has {} rows\n",
                                       update_count, input_ids.size())};
    }

    std::unordered_map<ID, std::size_t> input_indices;
    if (has_explicit_ids) {
        input_indices.reserve(input_ids.size());
        for (std::size_t row{}; row != input_ids.size(); ++row) {
            input_indices.emplace(input_ids[row], row);
        }
    }

    for (std::size_t update_row{}; update_row != update_count; ++update_row) {
        std::size_t input_row{};
        if (has_explicit_ids) {
            ID const update_id = update_ids[update_row];
            if (is_nan(update_id)) {
                continue;
            }
            auto const found = input_indices.find(update_id);
            if (found == input_indices.end()) {
                continue;
            }
            input_row = found->second;
        } else {
            input_row = update_row;
        }

        [&]<std::size_t... field_indices>(std::index_sequence<field_indices...>) {
            ((std::get<field_indices>(result)[input_row] = apply_update(
                  std::get<field_indices>(result)[input_row],
                  get_attribute_value<typename std::tuple_element_t<field_indices, FieldsTuple>::value_type>(
                      update_attributes[field_indices], update_row))),
             ...);
        }(indices);
    }
    return result;
}

template <std::size_t field_count> struct EffectiveRuleData {
    std::array<meta_data::ConstAttributeView, field_count> update_attributes;
    std::vector<ID> input_ids;
    meta_data::ConstAttributeView update_ids;
};

template <class FieldsTuple, std::size_t field_count = std::tuple_size_v<FieldsTuple>>
inline EffectiveRuleData<field_count> get_effective_rule_data(ValidationContext const& context,
                                                              std::string_view component_name,
                                                              FieldsTuple const& fields, Idx scenario_idx) {
    auto const update_attributes = get_attribute_views(context.get_update(), component_name, fields, scenario_idx);
    auto const input_ids_view = meta_data::get_attribute_view(context.get_input(), component_name, "id");
    return {.update_attributes = update_attributes,
            .input_ids = input_ids_view.as<ID>() | std::ranges::to<std::vector<ID>>(),
            .update_ids = meta_data::get_attribute_view(context.get_update(), component_name, "id", scenario_idx)};
}

template <class RuleType, class FieldsTuple, std::size_t field_count, class Ids>
inline void add_multi_field_issues(std::array<meta_data::ConstAttributeView, field_count> const& attributes,
                                   Ids const& ids, FieldsTuple const& fields, RuleType const& rule,
                                   std::string_view component_name, Issues& issues) {
    constexpr auto indices = std::make_index_sequence<field_count>{};
    add_issue(issues, RuleType::code, component_name, get_field_names(fields),
              find_invalid_ids<RuleType, FieldsTuple>(attributes, ids, fields, rule, indices));
}

template <class RuleType, class ValuesTuple, std::size_t... indices>
inline std::vector<ID> find_invalid_effective_ids(ValuesTuple const& values, std::vector<ID> const& ids,
                                                  RuleType const& rule, std::index_sequence<indices...>) {
    std::vector<ID> invalid_ids;
    for (std::size_t row{}; row != ids.size(); ++row) {
        if (std::invoke(rule, std::get<indices>(values)[row]...)) {
            invalid_ids.push_back(ids[row]);
        }
    }
    return invalid_ids;
}

template <class FieldsTuple, std::size_t field_count, std::size_t... indices>
inline bool update_row_has_value(std::array<meta_data::ConstAttributeView, field_count> const& update_attributes,
                                 FieldsTuple const&, std::size_t update_row,
                                 std::index_sequence<indices...> /*unused*/) {
    return (!is_nan(get_attribute_value<typename std::tuple_element_t<indices, FieldsTuple>::value_type>(
                update_attributes[indices], update_row)) ||
            ...);
}

template <class RuleType, class FieldsTuple, std::size_t field_count, std::size_t... indices>
inline bool update_rule_matches(std::array<meta_data::ConstAttributeView, field_count> const& input_attributes,
                                std::array<meta_data::ConstAttributeView, field_count> const& update_attributes,
                                FieldsTuple const&, RuleType const& rule, std::size_t input_row, std::size_t update_row,
                                std::index_sequence<indices...> /*unused*/) {
    return std::invoke(rule,
                       get_effective_attribute_value<typename std::tuple_element_t<indices, FieldsTuple>::value_type>(
                           input_attributes[indices], update_attributes[indices], input_row, update_row)...);
}

template <std::size_t field_count>
inline std::size_t get_update_row_count(std::array<meta_data::ConstAttributeView, field_count> const& update_attributes,
                                        meta_data::ConstAttributeView const& update_ids) {
    std::size_t row_count = narrow_cast<std::size_t>(update_ids.size);
    for (auto const& attribute : update_attributes) {
        if (attribute.size == 0) {
            continue;
        }
        if (row_count == 0) {
            row_count = narrow_cast<std::size_t>(attribute.size);
        }
        assert(narrow_cast<std::size_t>(attribute.size) == row_count);
    }
    return row_count;
}

template <class RuleType, class FieldsTuple, std::size_t field_count, class Ids>
inline void add_comparison_issues(std::array<meta_data::ConstAttributeView, field_count> const& attributes,
                                  Ids const& ids, FieldsTuple const& fields, RuleType const& rule,
                                  std::string_view component_name, std::string_view field, std::string_view reference,
                                  Issues& issues) {
    constexpr auto indices = std::make_index_sequence<field_count>{};
    add_comparison_issue(issues, RuleType::code, component_name, field, reference,
                         find_invalid_ids<RuleType, FieldsTuple>(attributes, ids, fields, rule, indices));
}

template <class RuleType, class ValuesTuple, class FieldsTuple>
inline void add_effective_comparison_issues(ValuesTuple const& values, std::vector<ID> const& ids, FieldsTuple const&,
                                            RuleType const& rule, std::string_view component_name,
                                            std::string_view field, std::string_view reference, Issues& issues) {
    constexpr auto indices = std::make_index_sequence<std::tuple_size_v<FieldsTuple>>{};
    add_comparison_issue(issues, RuleType::code, component_name, field, reference,
                         find_invalid_effective_ids(values, ids, rule, indices));
}

} // namespace detail

template <class Value, class RuleType>
inline RuleDefinition make_unary_rule(TypedField<Value> field, RuleType rule,
                                      ConditionalValidationType condition = ConditionalValidationType::always) {
    static_assert(rules::rule_c<RuleType, Value>, "Validation rule must support the typed field.");
    return {
        .code = RuleType::code,
        .fields = {field.name},
        .apply =
            [field, rule, condition](std::string_view component_name, ValidationContext const& context, Issues& issues,
                                     Idx /*scenario_idx*/) {
                if (!detail::is_applicable(condition, context)) {
                    return;
                }

                auto const& dataset = context.get_input();
                auto const ids_view = meta_data::get_attribute_view(dataset, component_name, "id");
                if (ids_view.meta_attribute == nullptr) {
                    return;
                }
                auto const attribute = detail::get_typed_attribute_view<Value>(dataset, component_name, field.name,
                                                                               ConstDataset::invalid_index);
                auto const ids = ids_view.as<ID>();
                auto const values = attribute.template as<Value>();
                assert(values.empty() || values.size() == ids.size());
                if (values.empty() && !ids.empty()) {
                    if (std::invoke(rule, meta_data::nan_value<Value>())) {
                        add_issue(issues, RuleType::code, component_name, field.name,
                                  ids | std::ranges::to<std::vector<ID>>());
                    }
                    return;
                }
                rules::apply(rule, values, ids, component_name, field.name, issues);
            },
    };
}

template <class Value, class RuleType>
inline RuleDefinition make_update_unary_rule(TypedField<Value> field, RuleType rule,
                                             ConditionalValidationType condition = ConditionalValidationType::always) {
    static_assert(rules::rule_c<RuleType, Value>, "Validation rule must support the typed field.");
    return {
        .code = RuleType::code,
        .fields = {field.name},
        .apply =
            [field, rule, condition](std::string_view component_name, ValidationContext const& context, Issues& issues,
                                     Idx scenario_idx) {
                if (!detail::is_applicable(condition, context)) {
                    return;
                }

                auto const& update = context.get_update();
                auto const attribute =
                    detail::get_typed_attribute_view<Value>(update, component_name, field.name, scenario_idx);
                if (attribute.meta_attribute == nullptr || attribute.size == 0) {
                    return;
                }

                auto const update_ids =
                    meta_data::get_attribute_view(update, component_name, "id", scenario_idx).as<ID>();
                bool const has_explicit_ids =
                    !update_ids.empty() && !std::ranges::all_of(update_ids, [](ID id) { return is_nan(id); });
                auto const input_ids = meta_data::get_component_ids_view(context.get_input(), component_name);

                auto const values = attribute.template as<Value>();
                auto const apply_to_ids = [&issues, &values, component_name, field, &rule](auto const& ids) {
                    assert(values.size() == ids.size());
                    std::vector<ID> invalid_ids;
                    for (auto const [value, id] : std::views::zip(values, ids)) {
                        if (is_nan(value) || is_nan(id)) {
                            continue;
                        }
                        if (std::invoke(rule, value)) {
                            invalid_ids.push_back(id);
                        }
                    }
                    add_issue(issues, RuleType::code, component_name, field.name, std::move(invalid_ids));
                };
                if (has_explicit_ids) {
                    apply_to_ids(update_ids);
                } else {
                    apply_to_ids(input_ids);
                }
            },
    };
}

template <class FieldsTuple, class RuleType>
inline RuleDefinition make_multi_field_rule(FieldsTuple fields, RuleType rule,
                                            ConditionalValidationType condition = ConditionalValidationType::always) {
    constexpr std::size_t field_count = std::tuple_size_v<FieldsTuple>;
    static_assert(field_count >= 2, "At least two fields are required.");
    static_assert(detail::rule_supports_fields<RuleType, FieldsTuple>(std::make_index_sequence<field_count>{}),
                  "Validation rule must support the typed fields.");
    return {
        .code = RuleType::code,
        .fields = detail::get_field_names(fields),
        .apply =
            [fields, rule, condition](std::string_view component_name, ValidationContext const& context, Issues& issues,
                                      Idx /*scenario_idx*/) {
                if (!detail::is_applicable(condition, context)) {
                    return;
                }
                auto const& dataset = context.get_input();
                auto const attributes =
                    detail::get_attribute_views(dataset, component_name, fields, ConstDataset::invalid_index);
                if (attributes.front().meta_attribute == nullptr) {
                    return;
                }
                auto const ids_view = meta_data::get_attribute_view(dataset, component_name, "id");
                auto const ids = ids_view.as<ID>();
                detail::add_multi_field_issues(attributes, ids, fields, rule, component_name, issues);
            },
    };
}

template <class FieldsTuple, class RuleType>
inline RuleDefinition
make_update_multi_field_rule(FieldsTuple fields, RuleType rule,
                             ConditionalValidationType condition = ConditionalValidationType::always) {
    constexpr std::size_t field_count = std::tuple_size_v<FieldsTuple>;
    static_assert(field_count >= 2, "At least two fields are required.");
    static_assert(detail::rule_supports_fields<RuleType, FieldsTuple>(std::make_index_sequence<field_count>{}),
                  "Validation rule must support the typed fields.");
    return {
        .code = RuleType::code,
        .fields = detail::get_field_names(fields),
        .apply =
            [fields, rule, condition](std::string_view component_name, ValidationContext const& context, Issues& issues,
                                      Idx scenario_idx) {
                if (!detail::is_applicable(condition, context)) {
                    return;
                }
                auto const input_ids_view = meta_data::get_attribute_view(context.get_input(), component_name, "id");
                if (input_ids_view.meta_attribute == nullptr) {
                    return;
                }
                auto const input_ids = input_ids_view.as<ID>();
                auto const input_attributes = detail::get_attribute_views(context.get_input(), component_name, fields,
                                                                          ConstDataset::invalid_index);

                auto const update_attributes =
                    detail::get_attribute_views(context.get_update(), component_name, fields, scenario_idx);
                if (std::ranges::all_of(update_attributes, [](auto const& attribute) {
                        return attribute.meta_attribute == nullptr || attribute.size == 0;
                    })) {
                    return;
                }

                auto const update_ids_view =
                    meta_data::get_attribute_view(context.get_update(), component_name, "id", scenario_idx);
                auto const update_ids = update_ids_view.as<ID>();
                bool const has_explicit_ids =
                    !update_ids.empty() && !std::ranges::all_of(update_ids, [](ID id) { return is_nan(id); });
                std::size_t const update_row_count = detail::get_update_row_count(update_attributes, update_ids_view);
                if (!has_explicit_ids && update_row_count != input_ids.size()) {
                    throw DatasetError{
                        std::format("Update data without explicit IDs has {} rows, but input data has {} rows\n",
                                    update_row_count, input_ids.size())};
                }

                constexpr auto indices = std::make_index_sequence<field_count>{};
                std::vector<ID> invalid_ids;
                for (std::size_t update_row{}; update_row != update_row_count; ++update_row) {
                    if (!detail::update_row_has_value(update_attributes, fields, update_row, indices)) {
                        continue;
                    }

                    std::size_t input_row{};
                    ID id{na_IntID};
                    if (has_explicit_ids) {
                        id = update_ids[update_row];
                        if (is_nan(id)) {
                            continue;
                        }
                        auto const found = context.id_to_component_element_map.find(id);
                        if (found == context.id_to_component_element_map.end() ||
                            found->second.component_type != component_name) {
                            continue;
                        }
                        input_row = narrow_cast<std::size_t>(found->second.element_idx);
                        assert(input_row < input_ids.size());
                    } else {
                        input_row = update_row;
                        id = input_ids[input_row];
                    }

                    if (detail::update_rule_matches(input_attributes, update_attributes, fields, rule, input_row,
                                                    update_row, indices)) {
                        invalid_ids.push_back(id);
                    }
                }
                add_issue(issues, RuleType::code, component_name, detail::get_field_names(fields),
                          std::move(invalid_ids));
            },
    };
}

template <class FieldsTuple, class Value, class RuleType>
inline RuleDefinition make_comparison_rule(FieldsTuple fields, TypedField<Value> tested_field, RuleType rule,
                                           std::string reference,
                                           ConditionalValidationType condition = ConditionalValidationType::always) {
    constexpr std::size_t field_count = std::tuple_size_v<FieldsTuple>;
    static_assert(detail::rule_supports_fields<RuleType, FieldsTuple>(std::make_index_sequence<field_count>{}),
                  "Comparison rule must support the typed fields.");
    return {
        .code = RuleType::code,
        .fields = detail::get_field_names(fields),
        .apply =
            [fields, tested_field, rule, reference, condition](std::string_view component_name,
                                                               ValidationContext const& context, Issues& issues,
                                                               Idx /*scenario_idx*/) {
                if (!detail::is_applicable(condition, context)) {
                    return;
                }
                auto const attributes = detail::get_attribute_views(context.get_input(), component_name, fields,
                                                                    ConstDataset::invalid_index);
                auto const ids = meta_data::get_attribute_view(context.get_input(), component_name, "id").as<ID>();
                detail::add_comparison_issues(attributes, ids, fields, rule, component_name, tested_field.name,
                                              reference, issues);
            },
    };
}

template <class FieldsTuple, class Value, class RuleType>
inline RuleDefinition
make_update_comparison_rule(FieldsTuple fields, TypedField<Value> tested_field, RuleType rule, std::string reference,
                            ConditionalValidationType condition = ConditionalValidationType::always) {
    constexpr std::size_t field_count = std::tuple_size_v<FieldsTuple>;
    static_assert(detail::rule_supports_fields<RuleType, FieldsTuple>(std::make_index_sequence<field_count>{}),
                  "Comparison rule must support the typed fields.");
    return {
        .code = RuleType::code,
        .fields = detail::get_field_names(fields),
        .apply =
            [fields, tested_field, rule, reference, condition](
                std::string_view component_name, ValidationContext const& context, Issues& issues, Idx scenario_idx) {
                if (!detail::is_applicable(condition, context)) {
                    return;
                }
                auto const input_attributes = detail::get_attribute_views(context.get_input(), component_name, fields,
                                                                          ConstDataset::invalid_index);
                auto const effective_data =
                    detail::get_effective_rule_data(context, component_name, fields, scenario_idx);
                auto const values =
                    detail::get_effective_values(input_attributes, effective_data.update_attributes, fields,
                                                 effective_data.input_ids, effective_data.update_ids);
                detail::add_effective_comparison_issues(values, effective_data.input_ids, fields, rule, component_name,
                                                        tested_field.name, reference, issues);
            },
    };
}

template <class Value>
inline RuleDefinition
make_greater_or_equal_rule(TypedField<Value> tested_field, TypedField<Value> reference_field,
                           ConditionalValidationType condition = ConditionalValidationType::always) {
    return make_comparison_rule(std::tuple{tested_field, reference_field}, tested_field, rules::is_greater_or_equal,
                                std::string{reference_field.name}, condition);
}

template <class Value>
inline RuleDefinition
make_update_greater_or_equal_rule(TypedField<Value> tested_field, TypedField<Value> reference_field,
                                  ConditionalValidationType condition = ConditionalValidationType::always) {
    return make_update_comparison_rule(std::tuple{tested_field, reference_field}, tested_field,
                                       rules::is_greater_or_equal, std::string{reference_field.name}, condition);
}

template <class Value>
inline RuleDefinition
make_greater_or_equal_ratio_rule(TypedField<Value> tested_field, TypedField<Value> numerator,
                                 TypedField<Value> denominator,
                                 ConditionalValidationType condition = ConditionalValidationType::always) {
    return make_comparison_rule(std::tuple{tested_field, numerator, denominator}, tested_field,
                                rules::is_greater_or_equal_ratio,
                                std::format("{}/{}", numerator.name, denominator.name), condition);
}

namespace detail {

template <class Value, class Status, class Ids>
inline std::vector<ID> find_non_identical_ids(std::array<meta_data::ConstAttributeView, 2> const& attributes,
                                              Ids const& ids) {
    std::vector<ID> enabled_ids;
    Value first{};
    bool has_first{false};
    bool differs{false};
    for (std::size_t row{}; row != ids.size(); ++row) {
        if (get_attribute_value<Status>(attributes[1], row) == Status{0}) {
            continue;
        }
        enabled_ids.push_back(ids[row]);
        Value const value = get_attribute_value<Value>(attributes[0], row);
        if (!has_first) {
            first = value;
            has_first = true;
        } else if (value != first) {
            differs = true;
        }
    }
    return differs ? enabled_ids : std::vector<ID>{};
}

template <class Value, class Status>
inline std::vector<ID> find_non_identical_ids(std::vector<Value> const& values, std::vector<Status> const& statuses,
                                              std::vector<ID> const& ids) {
    std::vector<ID> enabled_ids;
    Value first{};
    bool has_first{false};
    bool differs{false};
    for (std::size_t row{}; row != ids.size(); ++row) {
        if (statuses[row] == Status{0}) {
            continue;
        }
        enabled_ids.push_back(ids[row]);
        if (!has_first) {
            first = values[row];
            has_first = true;
        } else if (values[row] != first) {
            differs = true;
        }
    }
    return differs ? enabled_ids : std::vector<ID>{};
}

} // namespace detail

template <class Value, class Status>
inline RuleDefinition
make_enabled_identical_rule(TypedField<Value> value_field, TypedField<Status> status_field,
                            ConditionalValidationType condition = ConditionalValidationType::always) {
    static_assert(requires(Value value) { value != value; }, "Value field must support equality comparison.");
    static_assert(requires(Status status) { status == Status{0}; }, "Status field must be comparable with zero.");
    auto const fields = std::tuple{value_field, status_field};
    return {
        .code = RuleCode::not_identical,
        .fields = detail::get_field_names(fields),
        .apply =
            [fields, condition](std::string_view component_name, ValidationContext const& context, Issues& issues,
                                Idx /*scenario_idx*/) {
                if (!detail::is_applicable(condition, context)) {
                    return;
                }
                auto const attributes = detail::get_attribute_views(context.get_input(), component_name, fields,
                                                                    ConstDataset::invalid_index);
                if (attributes.front().meta_attribute == nullptr) {
                    return;
                }
                auto const ids_view = meta_data::get_attribute_view(context.get_input(), component_name, "id");
                auto const ids = ids_view.as<ID>();
                add_issue(issues, RuleCode::not_identical, component_name, std::get<0>(fields).name,
                          detail::find_non_identical_ids<Value, Status>(attributes, ids));
            },
    };
}

template <class Value, class Status>
inline RuleDefinition
make_update_enabled_identical_rule(TypedField<Value> value_field, TypedField<Status> status_field,
                                   ConditionalValidationType condition = ConditionalValidationType::always) {
    static_assert(requires(Value value) { value != value; }, "Value field must support equality comparison.");
    static_assert(requires(Status status) { status == Status{0}; }, "Status field must be comparable with zero.");
    auto const fields = std::tuple{value_field, status_field};
    return {
        .code = RuleCode::not_identical,
        .fields = detail::get_field_names(fields),
        .apply =
            [fields, condition](std::string_view component_name, ValidationContext const& context, Issues& issues,
                                Idx scenario_idx) {
                if (!detail::is_applicable(condition, context)) {
                    return;
                }
                auto const input_attributes = detail::get_attribute_views(context.get_input(), component_name, fields,
                                                                          ConstDataset::invalid_index);
                if (input_attributes.front().meta_attribute == nullptr) {
                    return;
                }
                auto const update_attributes =
                    detail::get_effective_rule_data(context, component_name, fields, scenario_idx);
                auto const values =
                    detail::get_effective_values(input_attributes, update_attributes.update_attributes, fields,
                                                 update_attributes.input_ids, update_attributes.update_ids);
                add_issue(issues, RuleCode::not_identical, component_name, std::get<0>(fields).name,
                          detail::find_non_identical_ids(std::get<0>(values), std::get<1>(values),
                                                         update_attributes.input_ids));
            },
    };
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
