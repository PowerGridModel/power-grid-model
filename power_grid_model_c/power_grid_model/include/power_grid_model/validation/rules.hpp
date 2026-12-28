// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "context.hpp"
#include "issues.hpp"

#include "../common/common.hpp"
#include "../common/enum.hpp"
#include "../common/enum_utils.hpp"
#include "../common/exception.hpp"
#include "../common/three_phase_tensor.hpp"
#include "power_grid_model/common/common.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <ranges>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace power_grid_model::validation {

enum class RuleCode : std::uint8_t {
    missing_value,
    infinity,
    not_greater_than_zero,
    not_less_than_one,
    not_less_than_or_equal_to,
    not_greater_than_or_equal_to_zero,
    not_in_inclusive_range,
    not_between,
    not_boolean,
    not_valid_enum,
    not_unique,
    not_greater_or_equal,
    not_identical,
    same_value,
    two_values_zero,
    multi_field_validation,
    pq_sigma_pair,
    transformer_clock,
    fault_phase,
    mixed_current_angle_measurement_type,
    mixed_power_current_sensor,
    missing_voltage_angle_measurement,
    invalid_voltage_regulation,
    invalid_id,
    id_not_in_dataset,  // TODO (nitbharambe): This is yet to be implemented. Can be done via the "all updated" sweep 
    unsupported_measured_terminal_type,
    invalid_associated_enum_value
};

} // namespace power_grid_model::validation

namespace power_grid_model::validation::rules {

template <class RuleType, class... ValueTypes>
concept rule_c = requires(RuleType const& rule, ValueTypes const&... values) {
    { RuleType::code } -> std::convertible_to<RuleCode>;
    { std::invoke(rule, values...) } -> std::convertible_to<bool>;
};

template <class RuleType, class ValueType, class FilterType>
concept filtered_rule_c = std::same_as<ValueType, FilterType> && rule_c<RuleType, ValueType, FilterType>;

namespace detail {

template <class View>
concept indexed_sized_view = requires(View const& view, std::size_t idx) {
    { view.size() } -> std::convertible_to<std::size_t>;
    view[idx];
};

template <indexed_sized_view AttributeSpan, indexed_sized_view IdSpan, class RuleType>
    requires rule_c<RuleType, std::remove_cvref_t<decltype(std::declval<AttributeSpan const&>()[std::size_t{}])>>
inline std::vector<ID> find_ids(AttributeSpan const& attribute_span, IdSpan const& ids, RuleType const& rule) {
    assert(attribute_span.size() == ids.size()); // NOSONAR(S6994) // false positive: input may not have constexpr size

    std::vector<ID> result;
    for (std::size_t idx{}; idx != attribute_span.size(); ++idx) {
        if (std::invoke(rule, attribute_span[idx])) {
            result.push_back(ids[idx]);
        }
    }
    return result;
}

} // namespace detail

struct Required {
    static constexpr RuleCode code{RuleCode::missing_value};

    template <class Value> constexpr bool operator()(Value const& value) const { return is_nan(value); }
};
inline constexpr Required is_required;

struct Finite {
    static constexpr RuleCode code{RuleCode::infinity};

    template <class Value>
        requires(std::floating_point<std::remove_cvref_t<Value>> ||
                 std::same_as<std::remove_cvref_t<Value>, RealValue<asymmetric_t>>)
    constexpr bool operator()(Value const& value) const {
        return is_inf(value);
    }
};
inline constexpr Finite is_finite;

struct GreaterThanZero {
    static constexpr RuleCode code{RuleCode::not_greater_than_zero};

    template <class Value>
        requires(std::floating_point<std::remove_cvref_t<Value>> ||
                 std::same_as<std::remove_cvref_t<Value>, RealValue<asymmetric_t>>)
    constexpr bool operator()(Value const& value) const {
        if constexpr (std::floating_point<std::remove_cvref_t<Value>>) {
            return value <= Value{0};
        } else {
            return (value <= Value{0}).any();
        }
    }
};
inline constexpr GreaterThanZero is_greater_than_zero;

struct LessThanOne {
    static constexpr RuleCode code{RuleCode::not_less_than_one};

    template <class Value>
        requires std::floating_point<std::remove_cvref_t<Value>>
    constexpr bool operator()(Value const& value) const {
        return value >= Value{1};
    }
};
inline constexpr LessThanOne is_less_than_one;

struct BetweenZeroAndOne {
    static constexpr RuleCode code{RuleCode::not_between};

    template <class Value>
        requires std::floating_point<std::remove_cvref_t<Value>>
    constexpr bool operator()(Value const& value) const {
        return value <= Value{0} || value >= Value{1};
    }
};
inline constexpr BetweenZeroAndOne is_between_zero_and_one;

template <auto bound>
    requires std::floating_point<decltype(bound)>
struct LessThanOrEqualTo {
    static constexpr RuleCode code{RuleCode::not_less_than_or_equal_to};

    template <class Value>
        requires std::floating_point<std::remove_cvref_t<Value>>
    constexpr bool operator()(Value const& value) const {
        using Bound = decltype(bound);
        using CommonType = std::common_type_t<Value, Bound>;
        return static_cast<CommonType>(value) > static_cast<CommonType>(bound);
    }
};
template <auto bound>
    requires std::is_constructible_v<LessThanOrEqualTo<bound>>
inline constexpr LessThanOrEqualTo<bound> is_less_than_or_equal_to;

struct GreaterThanOrEqualToZero {
    static constexpr RuleCode code{RuleCode::not_greater_than_or_equal_to_zero};

    template <class Value>
        requires(std::integral<std::remove_cvref_t<Value>> || std::floating_point<std::remove_cvref_t<Value>>)
    constexpr bool operator()(Value const& value) const {
        return value < Value{0};
    }
};
inline constexpr GreaterThanOrEqualToZero is_greater_than_or_equal_to_zero;

template <std::integral auto lower_bound, std::integral auto upper_bound>
    requires(std::common_with<decltype(lower_bound), decltype(upper_bound)> && std::cmp_less(lower_bound, upper_bound))
struct InInclusiveRange {
    static constexpr RuleCode code{RuleCode::not_in_inclusive_range};

    template <class Value>
        requires std::integral<std::remove_cvref_t<Value>>
    constexpr bool operator()(Value const& value) const {
        using LowerBoundType = decltype(lower_bound);
        static_assert(std::integral<LowerBoundType>);
        return std::cmp_less(value, lower_bound) || std::cmp_greater(value, upper_bound);
    }
};
template <auto lower_bound, auto upper_bound>
    requires std::default_initializable<InInclusiveRange<lower_bound, upper_bound>>
inline constexpr InInclusiveRange<lower_bound, upper_bound> is_in_inclusive_range;

struct Boolean {
    static constexpr RuleCode code{RuleCode::not_boolean};

    template <class Value>
        requires(std::integral<std::remove_cvref_t<Value>> || std::floating_point<std::remove_cvref_t<Value>>)
    constexpr bool operator()(Value const& value) const {
        return value != Value{0} && value != Value{1};
    }
};
inline constexpr Boolean is_boolean;

template <typename EnumType>
    requires std::is_enum_v<EnumType>
struct Enum {
    static constexpr RuleCode code{RuleCode::not_valid_enum};

    template <class Value>
        requires(std::same_as<std::remove_cvref_t<Value>, EnumType> ||
                 std::same_as<std::remove_cvref_t<Value>, std::underlying_type_t<EnumType>>)
    constexpr bool operator()(Value const& value) const {
        using enum_utils::is_valid;
        return !(is_valid(static_cast<EnumType>(value)) || is_nan(value));
    }
};
template <typename EnumType>
    requires(std::is_enum_v<EnumType>)
inline constexpr Enum<EnumType> is_enum;

struct Unique {
    static constexpr RuleCode code{RuleCode::not_unique};

    constexpr bool operator()(bool is_unique) const { return !is_unique; }
};

struct GreaterOrEqual {
    static constexpr RuleCode code{RuleCode::not_greater_or_equal};

    template <class Value, class Reference>
        requires std::is_arithmetic_v<std::remove_cvref_t<Value>> &&
                 std::is_arithmetic_v<std::remove_cvref_t<Reference>>
    constexpr bool operator()(Value const& value, Reference const& reference) const {
        using CommonType = std::common_type_t<std::remove_cvref_t<Value>, std::remove_cvref_t<Reference>>;
        return static_cast<CommonType>(value) < static_cast<CommonType>(reference);
    }
};
inline constexpr GreaterOrEqual is_greater_or_equal;

struct GreaterOrEqualRatio {
    static constexpr RuleCode code{RuleCode::not_greater_or_equal};

    template <class Value, class Numerator, class Denominator>
        requires std::floating_point<std::remove_cvref_t<Value>> &&
                 std::floating_point<std::remove_cvref_t<Numerator>> &&
                 std::floating_point<std::remove_cvref_t<Denominator>>
    constexpr bool operator()(Value const& value, Numerator const& numerator, Denominator const& denominator) const {
        using CommonType = std::common_type_t<std::remove_cvref_t<Value>, std::remove_cvref_t<Numerator>,
                                              std::remove_cvref_t<Denominator>>;
        return static_cast<CommonType>(value) <
               static_cast<CommonType>(numerator) / static_cast<CommonType>(denominator);
    }
};
inline constexpr GreaterOrEqualRatio is_greater_or_equal_ratio;

struct TransformerClock {
    static constexpr RuleCode code{RuleCode::transformer_clock};

    constexpr bool operator()(IntS clock, WindingType winding_from, WindingType winding_to) const {
        bool const winding_from_is_wye = winding_from == WindingType::wye || winding_from == WindingType::wye_n;
        bool const winding_to_is_wye = winding_to == WindingType::wye || winding_to == WindingType::wye_n;
        bool const clock_is_odd = clock % IntS{2} != IntS{0};
        return (!clock_is_odd && winding_from_is_wye != winding_to_is_wye) ||
               (clock_is_odd && winding_from_is_wye == winding_to_is_wye);
    }
};
inline constexpr TransformerClock valid_transformer_clock;

struct FaultPhase {
    static constexpr RuleCode code{RuleCode::fault_phase};

    constexpr bool operator()(FaultType fault_type, power_grid_model::FaultPhase fault_phase) const {
        using enum power_grid_model::FaultPhase;
        switch (fault_type) {
        case FaultType::three_phase:
            return fault_phase != abc && fault_phase != default_value && fault_phase != nan;
        case FaultType::single_phase_to_ground:
            return fault_phase != a && fault_phase != b && fault_phase != c && fault_phase != default_value &&
                   fault_phase != nan;
        case FaultType::two_phase:
        case FaultType::two_phase_to_ground:
            return fault_phase != ab && fault_phase != ac && fault_phase != bc && fault_phase != default_value &&
                   fault_phase != nan;
        case FaultType::nan:
            return true;
        }
        return true;
    }
};
inline constexpr FaultPhase valid_fault_phase;

struct ValidId {
    static constexpr RuleCode code{RuleCode::invalid_id};

    std::reference_wrapper<IDToComponentElementMap const> id_to_component_element_map;
    std::span<std::string_view const> ref_components;

    bool operator()(ID id) const {
        auto const& id_map = id_to_component_element_map.get();
        auto const it = id_map.find(id);
        return it == id_map.end() || !std::ranges::contains(ref_components, it->second.component_type);
    }
};

struct ReferencedLoadGenType {
    static constexpr RuleCode code{RuleCode::invalid_voltage_regulation};
    static constexpr std::array component_types{"sym_load", "asym_load", "sym_gen", "asym_gen"};

    IDToComponentElementMap const* id_to_component_element_map;
    std::array<meta_data::ConstAttributeView, component_types.size()> type_attributes;

    bool operator()(ID target_id) const {
        auto const target = id_to_component_element_map->find(target_id);
        if (target == id_to_component_element_map->end()) {
            return false;
        }
        auto const component_idx =
            std::ranges::find(component_types, target->second.component_type) - component_types.begin();
        if (component_idx == narrow_cast<Idx>(component_types.size())) {
            return false;
        }
        auto const& type_attribute = type_attributes[narrow_cast<std::size_t>(component_idx)];
        return !type_attribute.empty() &&
               type_attribute.template get_value_unchecked<LoadGenType>(
                   narrow_cast<std::size_t>(target->second.element_idx)) != LoadGenType::const_pq;
    }
};

struct AssociatedControlSide {
    using ControlSides = std::span<ControlSide const>;
    using ComponentTable = std::span<std::pair<std::string_view, ControlSides> const>;

    static constexpr RuleCode code{RuleCode::invalid_associated_enum_value};

    std::reference_wrapper<IDToComponentElementMap const> id_to_component_element_map;
    ComponentTable component_to_control_sides;

    bool operator()(ControlSide control_side, ID regulated_object) const {
        auto const& id_map = id_to_component_element_map.get();
        auto const target = id_map.find(regulated_object);
        if (target == id_map.end()) {
            return false;
        }
        auto const component_it = std::ranges::find(component_to_control_sides, target->second.component_type,
                                                    &std::pair<std::string_view, ControlSides>::first);
        return component_it != component_to_control_sides.end() &&
               !std::ranges::contains(component_it->second, control_side);
    }
};

template <class FilterType> struct FilteredValidId {
    using RefComponents = std::span<std::string_view const>;
    using FilterTable = std::span<std::pair<FilterType, RefComponents> const>;

    static constexpr RuleCode code{RuleCode::invalid_id};

    std::reference_wrapper<IDToComponentElementMap const> id_to_component_element_map;
    FilterTable filter_to_ref_components;

    template <class FilterValue>
        requires std::same_as<FilterType, std::remove_cvref_t<FilterValue>>
    bool operator()(ID id_attribute, FilterValue const& filter_value) const {
        auto const filter_it =
            std::ranges::find(filter_to_ref_components, filter_value, &std::pair<FilterType, RefComponents>::first);
        if (filter_it == filter_to_ref_components.end()) {
            return false;
        }
        auto const& id_map = id_to_component_element_map.get();
        auto const it = id_map.find(id_attribute);
        return it == id_map.end() || !std::ranges::contains(filter_it->second, it->second.component_type);
    }
};

template <class RuleType, detail::indexed_sized_view AttributeSpan, detail::indexed_sized_view IdSpan>
    requires rule_c<RuleType, std::remove_cvref_t<decltype(std::declval<AttributeSpan const&>()[std::size_t{}])>>
inline void apply(RuleType const& rule, AttributeSpan const& attribute_span, IdSpan const& ids,
                  std::string_view component, std::string_view field, Issues& issues) {
    add_issue(issues, RuleType::code, component, field, detail::find_ids(attribute_span, ids, rule));
}

struct NotBothZero {
    static constexpr RuleCode code{RuleCode::two_values_zero};

    template <class FirstValue, class SecondValue>
        requires std::same_as<std::remove_cvref_t<FirstValue>, std::remove_cvref_t<SecondValue>> &&
                 (std::floating_point<std::remove_cvref_t<FirstValue>> ||
                  std::same_as<std::remove_cvref_t<FirstValue>, RealValue<asymmetric_t>>)
    constexpr bool operator()(FirstValue const& first, SecondValue const& second) const {
        using Value = std::remove_cvref_t<FirstValue>;
        if constexpr (std::same_as<Value, RealValue<asymmetric_t>>) {
            return ((first == Value{0}) && (second == Value{0})).any();
        } else {
            return first == Value{0} && second == Value{0};
        }
    }
};
inline constexpr NotBothZero not_both_zero;

struct NotTwoValuesEqual {
    static constexpr RuleCode code{RuleCode::same_value};

    template <class FirstValue, class SecondValue>
        requires std::same_as<std::remove_cvref_t<FirstValue>, std::remove_cvref_t<SecondValue>>
    constexpr bool operator()(FirstValue const& first, SecondValue const& second) const {
        using Value = std::remove_cvref_t<FirstValue>;
        if constexpr (std::same_as<Value, RealValue<asymmetric_t>>) {
            return (first == second).any();
        } else {
            return first == second;
        }
    }
};
inline constexpr NotTwoValuesEqual not_two_values_equal;

namespace detail {

template <class Value> constexpr bool has_missing_value(Value const& value) {
    if constexpr (std::same_as<std::remove_cvref_t<Value>, RealValue<asymmetric_t>>) {
        return value.isNaN().any();
    } else {
        return is_nan(value);
    }
}

template <class Value> constexpr bool has_non_missing_value(Value const& value) {
    if constexpr (std::same_as<std::remove_cvref_t<Value>, RealValue<asymmetric_t>>) {
        return (!value.isNaN()).any();
    } else {
        return !is_nan(value);
    }
}

} // namespace detail

struct NoStrictSubsetMissing {
    static constexpr RuleCode code{RuleCode::multi_field_validation};

    template <class... Values> constexpr bool operator()(Values const&... values) const {
        static_assert(sizeof...(Values) >= 2, "At least two fields are required.");
        return (detail::has_missing_value(values) || ...) && (detail::has_non_missing_value(values) || ...);
    }
};
inline constexpr NoStrictSubsetMissing no_strict_subset_missing;

struct NotAllMissing {
    static constexpr RuleCode code{RuleCode::multi_field_validation};

    template <class... Values> constexpr bool operator()(Values const&... values) const {
        static_assert(sizeof...(Values) >= 2, "At least two fields are required.");
        return (detail::has_missing_value(values) && ...);
    }
};
inline constexpr NotAllMissing not_all_missing;

struct PowerSigmaAlternative {
    static constexpr RuleCode code{RuleCode::missing_value};

    template <class PowerSigma, class PSigma, class QSigma>
    constexpr bool operator()(PowerSigma const& power_sigma, PSigma const& p_sigma, QSigma const& q_sigma) const {
        if constexpr (std::same_as<std::remove_cvref_t<PSigma>, RealValue<asymmetric_t>>) {
            return is_nan(power_sigma) && p_sigma.isNaN().all() && q_sigma.isNaN().all();
        } else {
            return is_nan(power_sigma) && is_nan(p_sigma) && is_nan(q_sigma);
        }
    }
};
inline constexpr PowerSigmaAlternative valid_power_sigma_alternative;

struct PQSigmaPair {
    static constexpr RuleCode code{RuleCode::pq_sigma_pair};

    template <class Value>
        requires(std::floating_point<std::remove_cvref_t<Value>> ||
                 std::same_as<std::remove_cvref_t<Value>, RealValue<asymmetric_t>>)
    constexpr bool operator()(Value const& p_sigma, Value const& q_sigma) const {
        if constexpr (std::same_as<std::remove_cvref_t<Value>, RealValue<asymmetric_t>>) {
            auto const p_missing = p_sigma.isNaN();
            auto const q_missing = q_sigma.isNaN();
            return (p_missing != q_missing).any() || (p_missing.any() && !p_missing.all()) ||
                   (q_missing.any() && !q_missing.all());
        } else {
            return is_nan(p_sigma) != is_nan(q_sigma);
        }
    }
};
inline constexpr PQSigmaPair valid_pq_sigma;

struct EffectiveGreaterOrEqualRatio {
    static constexpr RuleCode code{RuleCode::not_greater_or_equal};

    constexpr bool operator()(double endpoint_value, double endpoint_numerator, double base_value,
                              double base_numerator, double denominator) const {
        if (is_nan(endpoint_value) && is_nan(endpoint_numerator)) {
            return false;
        }
        double const value = is_nan(endpoint_value) ? base_value : endpoint_value;
        double const numerator = is_nan(endpoint_numerator) ? base_numerator : endpoint_numerator;
        return value < numerator / denominator;
    }
};
inline constexpr EffectiveGreaterOrEqualRatio effective_is_greater_or_equal_ratio;

struct TapPositionInRange {
    static constexpr RuleCode code{RuleCode::not_in_inclusive_range};

    constexpr bool operator()(IntS tap_pos, IntS tap_min, IntS tap_max, IntS tap_nom) const {
        if (is_nan(tap_min) || is_nan(tap_max)) {
            return false;
        }
        IntS const effective_tap_nom = is_nan(tap_nom) ? IntS{0} : tap_nom;
        IntS const effective_tap_pos = is_nan(tap_pos) ? effective_tap_nom : tap_pos;
        return effective_tap_pos < tap_min || effective_tap_pos > tap_max;
    }
};
inline constexpr TapPositionInRange valid_tap_position;

struct TapNominalInRange {
    static constexpr RuleCode code{RuleCode::not_in_inclusive_range};

    constexpr bool operator()(IntS tap_nom, IntS tap_min, IntS tap_max) const {
        if (is_nan(tap_min) || is_nan(tap_max)) {
            return false;
        }
        IntS const effective_tap_nom = is_nan(tap_nom) ? IntS{0} : tap_nom;
        return effective_tap_nom < tap_min || effective_tap_nom > tap_max;
    }
};
inline constexpr TapNominalInRange valid_tap_nominal;

struct CurrentSensorTerminal {
    static constexpr RuleCode code{RuleCode::unsupported_measured_terminal_type};

    constexpr bool operator()(MeasuredTerminalType terminal) const {
        using enum MeasuredTerminalType;
        return terminal != branch_from && terminal != branch_to && terminal != branch3_1 && terminal != branch3_2 &&
               terminal != branch3_3 && !is_nan(terminal);
    }
};
inline constexpr CurrentSensorTerminal supported_current_sensor_terminal;

} // namespace power_grid_model::validation::rules
