// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "context.hpp"
#include "issues.hpp"
#include "registry.hpp"
#include "rule_adapters.hpp"
#include "rules.hpp"

#include "../auxiliary/dataset.hpp"
#include "../common/common.hpp"
#include "../common/enum.hpp"
#include "../common/three_phase_tensor.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <concepts>
#include <format>
#include <map>
#include <ranges>
#include <set>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace power_grid_model::validation::specialized {

namespace detail {

struct CrossComponentRuleResult {
    std::vector<QualifiedField> fields;
    std::vector<QualifiedObject> objects;
};

template <class FieldsTuple, class Evaluator>
    requires std::invocable<Evaluator, std::string_view, ValidationContext const&, Idx> &&
             std::same_as<std::invoke_result_t<Evaluator, std::string_view, ValidationContext const&, Idx>,
                          std::vector<ID>>
inline RuleDefinition make_component_rule(RuleCode code, FieldsTuple fields, Evaluator evaluator,
                                          ConditionalValidationType condition) {
    auto const field_names = validation::detail::get_field_names(fields);
    return {
        .code = code,
        .apply =
            [code, field_names, evaluator](std::string_view component, ValidationContext const& context, Issues& issues,
                                           Idx scenario) {
                add_issue(issues, code, component, field_names, std::invoke(evaluator, component, context, scenario));
            },
        .condition = condition,
    };
}

template <class Evaluator>
    requires std::invocable<Evaluator, std::string_view, ValidationContext const&, Idx> &&
             std::same_as<std::invoke_result_t<Evaluator, std::string_view, ValidationContext const&, Idx>,
                          std::vector<CrossComponentRuleResult>>
inline RuleDefinition make_cross_component_rule(RuleCode code, Evaluator evaluator,
                                                ConditionalValidationType condition) {
    return {
        .code = code,
        .apply =
            [code, evaluator](std::string_view component, ValidationContext const& context, Issues& issues,
                              Idx scenario) {
                for (auto& result : std::invoke(evaluator, component, context, scenario)) {
                    add_cross_component_issue(issues, code, std::move(result.fields), std::move(result.objects));
                }
            },
        .condition = condition,
    };
}

template <class FieldsTuple, std::size_t... indices>
inline auto get_update_attribute_views(ConstDataset const& dataset, std::string_view component_name,
                                       FieldsTuple const& fields, Idx scenario, std::index_sequence<indices...>) {
    std::array<meta_data::ConstAttributeView, sizeof...(indices)> result;
    auto const& component = dataset.dataset().get_component(component_name);
    (
        [&] {
            auto const& field = std::get<indices>(fields);
            if (!component.has_attribute(field.name)) {
                return;
            }
            auto& attribute = result[indices];
            attribute = meta_data::get_attribute_view(dataset, component_name, field.name, scenario);
            [[maybe_unused]] auto const values =
                attribute.template as<typename std::tuple_element_t<indices, FieldsTuple>::value_type>();
        }(),
        ...);
    return result;
}

template <class FieldsTuple>
inline auto get_update_attribute_views(ConstDataset const& dataset, std::string_view component_name,
                                       FieldsTuple const& fields, Idx scenario) {
    return get_update_attribute_views(dataset, component_name, fields, scenario,
                                      std::make_index_sequence<std::tuple_size_v<FieldsTuple>>{});
}

template <class FieldsTuple> class EffectiveComponentView {
  public:
    static constexpr std::size_t field_count = std::tuple_size_v<FieldsTuple>;

    EffectiveComponentView(ValidationContext const& context, std::string_view component, FieldsTuple fields,
                           Idx scenario)
        : fields_{fields},
          input_ids_{meta_data::get_attribute_view(context.get_input(), component, "id")},
          input_attributes_{validation::detail::get_attribute_views(context.get_input(), component, fields,
                                                                    ConstDataset::invalid_index)},
          update_attributes_{scenario == na_Idx
                                 ? std::array<meta_data::ConstAttributeView, field_count>{}
                                 : get_update_attribute_views(context.get_update(), component, fields, scenario)},
          positional_updates_{scenario != na_Idx} {
        if (scenario == na_Idx ||
            std::ranges::all_of(update_attributes_, [](auto const& attribute) { return attribute.size == 0; })) {
            positional_updates_ = false;
            return;
        }

        auto const update_ids = meta_data::get_component_ids_view(context.get_update(), component, scenario);
        bool const has_explicit_ids =
            !update_ids.empty() && !std::ranges::all_of(update_ids, [](ID id) { return is_nan(id); });
        std::size_t const update_row_count = validation::detail::get_attribute_row_count(update_attributes_);
        if (!has_explicit_ids) {
            if (update_row_count != size()) {
                throw DatasetError{
                    std::format("Update data without explicit IDs has {} rows, but input data has {} rows\n",
                                update_row_count, size())};
            }
            return;
        }

        positional_updates_ = false;
        auto const input_ids = meta_data::get_component_ids_view(context.get_input(), component);
        constexpr auto indices = std::make_index_sequence<field_count>{};
        for (std::size_t update_row{}; update_row != update_row_count; ++update_row) {
            if (!validation::detail::update_row_has_value(update_attributes_, fields_, update_row, indices)) {
                continue;
            }
            auto const target =
                validation::detail::get_update_target(context, component, input_ids, update_ids, update_row, true);
            if (target) {
                update_rows_by_input_row_[target->input_row] = update_row;
            }
        }
    }

    std::size_t size() const { return narrow_cast<std::size_t>(input_ids_.size); }

    ID id(std::size_t row) const { return validation::detail::get_attribute_value<ID>(input_ids_, row); }

    template <std::size_t field_index> auto value(std::size_t input_row) const {
        using Value = typename std::tuple_element_t<field_index, FieldsTuple>::value_type;
        if (auto const update_row = get_update_row(input_row); update_row) {
            return validation::detail::get_effective_attribute_value<Value>(
                input_attributes_[field_index], update_attributes_[field_index], input_row, *update_row);
        }
        return validation::detail::get_attribute_value<Value>(input_attributes_[field_index], input_row);
    }

  private:
    std::optional<std::size_t> get_update_row(std::size_t input_row) const {
        if (positional_updates_) {
            return input_row;
        }
        auto const found = update_rows_by_input_row_.find(input_row);
        return found == update_rows_by_input_row_.end() ? std::nullopt : std::optional<std::size_t>{found->second};
    }

    FieldsTuple fields_;
    meta_data::ConstAttributeView input_ids_;
    std::array<meta_data::ConstAttributeView, field_count> input_attributes_;
    std::array<meta_data::ConstAttributeView, field_count> update_attributes_;
    bool positional_updates_{false};
    std::unordered_map<std::size_t, std::size_t> update_rows_by_input_row_{};
};

template <class FieldsTuple>
inline EffectiveComponentView<FieldsTuple> get_effective_component_view(ValidationContext const& context,
                                                                        std::string_view component, FieldsTuple fields,
                                                                        Idx scenario) {
    return {context, component, fields, scenario};
}

template <class Value> constexpr bool has_finite_value(Value const& value) {
    if constexpr (std::same_as<std::remove_cvref_t<Value>, RealValue<asymmetric_t>>) {
        return value.isFinite().any();
    } else {
        return std::isfinite(value);
    }
}

template <class Value, class Status>
inline std::vector<ID> find_non_identical_enabled_ids(std::string_view component, ValidationContext const& context,
                                                      Idx scenario, TypedField<Value> value_field,
                                                      TypedField<Status> status_field) {
    auto const fields = std::tuple{value_field, status_field};
    auto const effective = get_effective_component_view(context, component, fields, scenario);
    std::vector<ID> enabled_ids;
    Value first{};
    bool has_first{false};
    bool differs{false};
    for (std::size_t row{}; row != effective.size(); ++row) {
        if (effective.template value<1>(row) == Status{0}) {
            continue;
        }
        enabled_ids.push_back(effective.id(row));
        Value const value = effective.template value<0>(row);
        if (!has_first) {
            first = value;
            has_first = true;
        } else if (value != first) {
            differs = true;
        }
    }
    return differs ? enabled_ids : std::vector<ID>{};
}

inline std::vector<ID> find_inconsistent_current_angle_ids(std::string_view component,
                                                           ValidationContext const& context) {
    auto const fields =
        std::tuple{typed_field<ID>("measured_object"), typed_field<MeasuredTerminalType>("measured_terminal_type"),
                   typed_field<AngleMeasurementType>("angle_measurement_type")};
    auto const data = get_effective_component_view(context, component, fields, na_Idx);

    using Terminal = std::pair<ID, MeasuredTerminalType>;
    std::map<Terminal, std::set<AngleMeasurementType>> terminal_angle_types;
    for (std::size_t row{}; row != data.size(); ++row) {
        terminal_angle_types[Terminal{data.template value<0>(row), data.template value<1>(row)}].insert(
            data.template value<2>(row));
    }

    std::vector<ID> invalid_ids;
    for (std::size_t row{}; row != data.size(); ++row) {
        if (terminal_angle_types.at(Terminal{data.template value<0>(row), data.template value<1>(row)}).size() > 1) {
            invalid_ids.push_back(data.id(row));
        }
    }
    return invalid_ids;
}

inline CrossComponentRuleResult find_mixed_sensor_objects(std::string_view power_component,
                                                          std::string_view current_component,
                                                          ValidationContext const& context) {
    CrossComponentRuleResult result{
        .fields = {{.component = std::string{power_component}, .field = "measured_object"},
                   {.component = std::string{power_component}, .field = "measured_terminal_type"},
                   {.component = std::string{current_component}, .field = "measured_object"},
                   {.component = std::string{current_component}, .field = "measured_terminal_type"}},
        .objects = {}};
    auto const fields =
        std::tuple{typed_field<ID>("measured_object"), typed_field<MeasuredTerminalType>("measured_terminal_type")};
    auto const power = get_effective_component_view(context, power_component, fields, na_Idx);
    auto const current = get_effective_component_view(context, current_component, fields, na_Idx);
    if (power.size() == 0 || current.size() == 0) {
        return result;
    }

    using Terminal = std::pair<ID, MeasuredTerminalType>;
    std::set<Terminal> power_terminals;
    for (std::size_t row{}; row != power.size(); ++row) {
        power_terminals.emplace(power.template value<0>(row), power.template value<1>(row));
    }

    std::set<Terminal> mixed_terminals;
    for (std::size_t row{}; row != current.size(); ++row) {
        Terminal terminal{current.template value<0>(row), current.template value<1>(row)};
        if (power_terminals.contains(terminal)) {
            mixed_terminals.insert(terminal);
        }
    }
    if (mixed_terminals.empty()) {
        return result;
    }

    for (std::size_t row{}; row != power.size(); ++row) {
        if (mixed_terminals.contains(Terminal{power.template value<0>(row), power.template value<1>(row)})) {
            result.objects.push_back({.component = std::string{power_component}, .id = power.id(row)});
        }
    }
    for (std::size_t row{}; row != current.size(); ++row) {
        if (mixed_terminals.contains(Terminal{current.template value<0>(row), current.template value<1>(row)})) {
            result.objects.push_back({.component = std::string{current_component}, .id = current.id(row)});
        }
    }
    return result;
}

template <symmetry_tag sym>
inline bool has_voltage_angle_measurement(ValidationContext const& context, std::string_view component, Idx scenario) {
    auto const fields = std::tuple{typed_field<RealValue<sym>>("u_angle_measured")};
    auto const data = get_effective_component_view(context, component, fields, scenario);
    for (std::size_t row{}; row != data.size(); ++row) {
        if (has_finite_value(data.template value<0>(row))) {
            return true;
        }
    }
    return false;
}

inline bool has_voltage_angle_measurement(ValidationContext const& context, Idx scenario) {
    return has_voltage_angle_measurement<symmetric_t>(context, "sym_voltage_sensor", scenario) ||
           has_voltage_angle_measurement<asymmetric_t>(context, "asym_voltage_sensor", scenario);
}

inline CrossComponentRuleResult find_missing_voltage_angle_objects(std::string_view current_component,
                                                                   ValidationContext const& context, Idx scenario) {
    CrossComponentRuleResult result{
        .fields = {{.component = std::string{current_component}, .field = "angle_measurement_type"},
                   {.component = "sym_voltage_sensor", .field = "u_angle_measured"},
                   {.component = "asym_voltage_sensor", .field = "u_angle_measured"}},
        .objects = {}};
    auto const fields = std::tuple{typed_field<AngleMeasurementType>("angle_measurement_type")};
    auto const current = get_effective_component_view(context, current_component, fields, na_Idx);
    std::vector<ID> global_ids;
    for (std::size_t row{}; row != current.size(); ++row) {
        if (current.template value<0>(row) == AngleMeasurementType::global_angle) {
            global_ids.push_back(current.id(row));
        }
    }
    if (global_ids.empty() || has_voltage_angle_measurement(context, scenario)) {
        return result;
    }

    for (std::string_view component : {"sym_voltage_sensor", "asym_voltage_sensor"}) {
        for (ID id : meta_data::get_component_ids_view(context.get_input(), component)) {
            result.objects.push_back({.component = std::string{component}, .id = id});
        }
    }
    for (ID id : global_ids) {
        result.objects.push_back({.component = std::string{current_component}, .id = id});
    }
    return result;
}

inline std::vector<ID> find_non_const_pq_voltage_regulator_target_ids(std::string_view component,
                                                                      ValidationContext const& context) {
    auto const regulator_fields = std::tuple{typed_field<ID>("regulated_object")};
    auto const regulators = get_effective_component_view(context, component, regulator_fields, na_Idx);
    std::unordered_map<std::string_view, meta_data::ConstAttributeView> type_attributes;
    std::vector<ID> invalid_ids;
    for (std::size_t row{}; row != regulators.size(); ++row) {
        auto const target = context.id_to_component_element_map.find(regulators.template value<0>(row));
        if (target == context.id_to_component_element_map.end()) {
            continue;
        }
        auto const component_type = target->second.component_type;
        if (component_type != "sym_load" && component_type != "asym_load" && component_type != "sym_gen" &&
            component_type != "asym_gen") {
            continue;
        }
        auto attribute_it = type_attributes.find(component_type);
        if (attribute_it == type_attributes.end()) {
            auto const attribute = meta_data::get_attribute_view(context.get_input(), component_type, "type");
            [[maybe_unused]] auto const values = attribute.template as<LoadGenType>();
            attribute_it = type_attributes.emplace(component_type, attribute).first;
        }
        auto const target_type = validation::detail::get_attribute_value<LoadGenType>(
            attribute_it->second, narrow_cast<std::size_t>(target->second.element_idx));
        if (target_type != LoadGenType::const_pq) {
            invalid_ids.push_back(regulators.id(row));
        }
    }
    return invalid_ids;
}

inline std::vector<ID> find_voltage_regulator_u_ref_conflicts(std::string_view component,
                                                              ValidationContext const& context, Idx scenario) {
    std::map<ID, std::set<double>> node_u_refs;
    auto const source_fields =
        std::tuple{typed_field<IntS>("status"), typed_field<double>("u_ref"), typed_field<ID>("node")};
    auto const sources = get_effective_component_view(context, "source", source_fields, scenario);
    for (std::size_t row{}; row != sources.size(); ++row) {
        if (sources.template value<0>(row) != IntS{0}) {
            node_u_refs[sources.template value<2>(row)].insert(sources.template value<1>(row));
        }
    }
    for (auto& [node, values] : node_u_refs) {
        if (values.size() > 1) {
            values.clear();
        }
    }

    auto const load_gen_fields = std::tuple{typed_field<IntS>("status"), typed_field<ID>("node")};
    std::unordered_map<std::string_view, EffectiveComponentView<decltype(load_gen_fields)>> load_gen_views;
    auto const regulator_fields =
        std::tuple{typed_field<IntS>("status"), typed_field<double>("u_ref"), typed_field<ID>("regulated_object")};
    auto const regulators = get_effective_component_view(context, component, regulator_fields, scenario);
    std::map<ID, std::vector<ID>> regulators_by_node;
    for (std::size_t row{}; row != regulators.size(); ++row) {
        if (regulators.template value<0>(row) == IntS{0}) {
            continue;
        }
        auto const appliance = context.id_to_component_element_map.find(regulators.template value<2>(row));
        if (appliance == context.id_to_component_element_map.end()) {
            continue;
        }
        auto const component_type = appliance->second.component_type;
        if (component_type != "sym_load" && component_type != "asym_load" && component_type != "sym_gen" &&
            component_type != "asym_gen") {
            continue;
        }
        auto const load_gen_it =
            load_gen_views.try_emplace(component_type, context, component_type, load_gen_fields, scenario).first;
        auto const target_row = narrow_cast<std::size_t>(appliance->second.element_idx);
        assert(target_row < load_gen_it->second.size());
        if (load_gen_it->second.template value<0>(target_row) == IntS{0}) {
            continue;
        }
        ID const node = load_gen_it->second.template value<1>(target_row);
        node_u_refs[node].insert(regulators.template value<1>(row));
        regulators_by_node[node].push_back(regulators.id(row));
    }

    std::vector<ID> invalid_ids;
    for (auto const& [node, regulators] : regulators_by_node) {
        if (node_u_refs.at(node).size() > 1) {
            invalid_ids.insert(invalid_ids.end(), regulators.begin(), regulators.end());
        }
    }
    return invalid_ids;
}

} // namespace detail

template <class Value, class Status>
inline RuleDefinition
make_all_enabled_identical_rule(TypedField<Value> value_field, TypedField<Status> status_field,
                                ConditionalValidationType condition = ConditionalValidationType::always) {
    static_assert(requires(Value value) { value != value; }, "Value field must support equality comparison.");
    static_assert(requires(Status status) { status == Status{0}; }, "Status field must be comparable with zero.");
    auto const fields = std::tuple{value_field, status_field};
    return detail::make_component_rule(
        RuleCode::not_identical, fields,
        [value_field, status_field](std::string_view component, ValidationContext const& context, Idx scenario) {
            return detail::find_non_identical_enabled_ids(component, context, scenario, value_field, status_field);
        },
        condition);
}

inline RuleDefinition make_current_angle_measurement_rule() {
    auto const fields =
        std::tuple{typed_field<ID>("measured_object"), typed_field<MeasuredTerminalType>("measured_terminal_type"),
                   typed_field<AngleMeasurementType>("angle_measurement_type")};
    return detail::make_component_rule(
        RuleCode::mixed_current_angle_measurement_type, fields,
        [](std::string_view component, ValidationContext const& context, Idx) {
            return detail::find_inconsistent_current_angle_ids(component, context);
        },
        ConditionalValidationType::only_state_estimation);
}

inline RuleDefinition make_mixed_sensor_rule() {
    return detail::make_cross_component_rule(
        RuleCode::mixed_power_current_sensor,
        [](std::string_view component, ValidationContext const& context, Idx) {
            return std::vector{
                detail::find_mixed_sensor_objects(component, "sym_current_sensor", context),
                detail::find_mixed_sensor_objects(component, "asym_current_sensor", context),
            };
        },
        ConditionalValidationType::only_state_estimation);
}

inline RuleDefinition make_global_current_voltage_angle_rule() {
    return detail::make_cross_component_rule(
        RuleCode::missing_voltage_angle_measurement,
        [](std::string_view component, ValidationContext const& context, Idx scenario) {
            return std::vector{detail::find_missing_voltage_angle_objects(component, context, scenario)};
        },
        ConditionalValidationType::only_state_estimation);
}

inline RuleDefinition make_voltage_regulator_target_const_pq_rule() {
    auto const fields = std::tuple{typed_field<ID>("regulated_object")};
    return detail::make_component_rule(
        RuleCode::invalid_voltage_regulation, fields,
        [](std::string_view component, ValidationContext const& context, Idx) {
            return detail::find_non_const_pq_voltage_regulator_target_ids(component, context);
        },
        ConditionalValidationType::always);
}

inline RuleDefinition make_voltage_regulator_u_ref_rule() {
    auto const fields = std::tuple{typed_field<double>("u_ref")};
    return detail::make_component_rule(
        RuleCode::invalid_voltage_regulation, fields,
        [](std::string_view component, ValidationContext const& context, Idx scenario) {
            return detail::find_voltage_regulator_u_ref_conflicts(component, context, scenario);
        },
        ConditionalValidationType::always);
}

} // namespace power_grid_model::validation::specialized
