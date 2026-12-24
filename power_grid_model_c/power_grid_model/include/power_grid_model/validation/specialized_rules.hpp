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

template <class ValuesTuple> struct EffectiveComponentData {
    std::vector<ID> ids;
    ValuesTuple values;
};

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

template <class FieldsTuple, std::size_t field_count, std::size_t... indices>
inline auto materialize_effective_values(std::array<meta_data::ConstAttributeView, field_count> const& input_attributes,
                                         FieldsTuple const&, std::size_t row_count, std::index_sequence<indices...>) {
    auto const materialize = [row_count]<class Value>(meta_data::ConstAttributeView const& attribute) {
        std::vector<Value> values;
        values.reserve(row_count);
        for (std::size_t row{}; row != row_count; ++row) {
            values.push_back(validation::detail::get_attribute_value<Value>(attribute, row));
        }
        return values;
    };
    return std::tuple{materialize.template operator()<typename std::tuple_element_t<indices, FieldsTuple>::value_type>(
        input_attributes[indices])...};
}

template <class FieldsTuple>
inline auto get_effective_component_data(ValidationContext const& context, std::string_view component_name,
                                         FieldsTuple const& fields, Idx scenario_idx) {
    constexpr auto field_count = std::tuple_size_v<FieldsTuple>;
    constexpr auto indices = std::make_index_sequence<field_count>{};

    auto const input_attributes = validation::detail::get_attribute_views(context.get_input(), component_name, fields,
                                                                          ConstDataset::invalid_index);
    auto const input_ids =
        meta_data::get_component_ids_view(context.get_input(), component_name) | std::ranges::to<std::vector<ID>>();
    auto values = materialize_effective_values(input_attributes, fields, input_ids.size(), indices);
    if (scenario_idx == na_Idx) {
        return EffectiveComponentData{.ids = input_ids, .values = std::move(values)};
    }

    auto const update_attributes =
        get_update_attribute_views(context.get_update(), component_name, fields, scenario_idx);
    if (std::ranges::all_of(update_attributes, [](auto const& attribute) { return attribute.size == 0; })) {
        return EffectiveComponentData{.ids = input_ids, .values = std::move(values)};
    }

    auto const update_ids = meta_data::get_component_ids_view(context.get_update(), component_name, scenario_idx);
    bool const has_explicit_ids =
        !update_ids.empty() && !std::ranges::all_of(update_ids, [](ID id) { return is_nan(id); });
    std::size_t const update_row_count = validation::detail::get_attribute_row_count(update_attributes);
    if (!has_explicit_ids && update_row_count != input_ids.size()) {
        throw DatasetError{std::format("Update data without explicit IDs has {} rows, but input data has {} rows\n",
                                       update_row_count, input_ids.size())};
    }

    for (std::size_t update_row{}; update_row != update_row_count; ++update_row) {
        if (!validation::detail::update_row_has_value(update_attributes, fields, update_row, indices)) {
            continue;
        }

        auto const target = validation::detail::get_update_target(context, component_name, input_ids, update_ids,
                                                                  update_row, has_explicit_ids);
        if (!target) {
            continue;
        }
        std::size_t const input_row = target->input_row;

        [&]<std::size_t... field_indices>(std::index_sequence<field_indices...>) {
            ((std::get<field_indices>(values)[input_row] = validation::detail::get_effective_attribute_value<
                  typename std::tuple_element_t<field_indices, FieldsTuple>::value_type>(
                  input_attributes[field_indices], update_attributes[field_indices], input_row, update_row)),
             ...);
        }(indices);
    }
    return EffectiveComponentData{.ids = input_ids, .values = std::move(values)};
}

template <class Value>
inline std::vector<Value> get_effective_values(ValidationContext const& context, std::string_view component,
                                               std::string_view field, Idx scenario) {
    auto fields = std::tuple{typed_field<Value>(field)};
    auto data = get_effective_component_data(context, component, fields, scenario);
    return std::get<0>(data.values);
}

template <class Value> constexpr bool has_finite_value(Value const& value) {
    if constexpr (std::same_as<std::remove_cvref_t<Value>, RealValue<asymmetric_t>>) {
        return value.isFinite().any();
    } else {
        return std::isfinite(value);
    }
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

template <class Value, class Status>
inline std::vector<ID> find_non_identical_enabled_ids(std::string_view component, ValidationContext const& context,
                                                      Idx scenario, TypedField<Value> value_field,
                                                      TypedField<Status> status_field) {
    auto const fields = std::tuple{value_field, status_field};
    auto const effective = get_effective_component_data(context, component, fields, scenario);
    return find_non_identical_ids(std::get<0>(effective.values), std::get<1>(effective.values), effective.ids);
}

inline std::vector<ID> find_inconsistent_current_angle_ids(std::string_view component,
                                                           ValidationContext const& context) {
    auto const fields =
        std::tuple{typed_field<ID>("measured_object"), typed_field<MeasuredTerminalType>("measured_terminal_type"),
                   typed_field<AngleMeasurementType>("angle_measurement_type")};
    auto const data = get_effective_component_data(context, component, fields, na_Idx);
    auto const& measured_objects = std::get<0>(data.values);
    auto const& terminal_types = std::get<1>(data.values);
    auto const& angle_types = std::get<2>(data.values);

    using Terminal = std::pair<ID, MeasuredTerminalType>;
    std::map<Terminal, std::set<AngleMeasurementType>> terminal_angle_types;
    for (std::size_t row{}; row != data.ids.size(); ++row) {
        terminal_angle_types[Terminal{measured_objects[row], terminal_types[row]}].insert(angle_types[row]);
    }

    std::vector<ID> invalid_ids;
    for (std::size_t row{}; row != data.ids.size(); ++row) {
        if (terminal_angle_types.at(Terminal{measured_objects[row], terminal_types[row]}).size() > 1) {
            invalid_ids.push_back(data.ids[row]);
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
    auto const power = get_effective_component_data(context, power_component, fields, na_Idx);
    auto const current = get_effective_component_data(context, current_component, fields, na_Idx);
    if (power.ids.empty() || current.ids.empty()) {
        return result;
    }

    auto const& power_objects = std::get<0>(power.values);
    auto const& power_terminal_types = std::get<1>(power.values);
    auto const& current_objects = std::get<0>(current.values);
    auto const& current_terminal_types = std::get<1>(current.values);

    using Terminal = std::pair<ID, MeasuredTerminalType>;
    std::set<Terminal> power_terminals;
    for (std::size_t row{}; row != power.ids.size(); ++row) {
        power_terminals.emplace(power_objects[row], power_terminal_types[row]);
    }

    std::set<Terminal> mixed_terminals;
    for (std::size_t row{}; row != current.ids.size(); ++row) {
        Terminal terminal{current_objects[row], current_terminal_types[row]};
        if (power_terminals.contains(terminal)) {
            mixed_terminals.insert(terminal);
        }
    }
    if (mixed_terminals.empty()) {
        return result;
    }

    for (std::size_t row{}; row != power.ids.size(); ++row) {
        if (mixed_terminals.contains(Terminal{power_objects[row], power_terminal_types[row]})) {
            result.objects.push_back({.component = std::string{power_component}, .id = power.ids[row]});
        }
    }
    for (std::size_t row{}; row != current.ids.size(); ++row) {
        if (mixed_terminals.contains(Terminal{current_objects[row], current_terminal_types[row]})) {
            result.objects.push_back({.component = std::string{current_component}, .id = current.ids[row]});
        }
    }
    return result;
}

template <symmetry_tag sym>
inline bool has_voltage_angle_measurement(ValidationContext const& context, std::string_view component, Idx scenario) {
    auto const values = get_effective_values<RealValue<sym>>(context, component, "u_angle_measured", scenario);
    return std::ranges::any_of(values, [](auto const& value) { return has_finite_value(value); });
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
    auto const current = get_effective_component_data(context, current_component, fields, na_Idx);
    auto const& angle_types = std::get<0>(current.values);
    std::vector<ID> global_ids;
    for (std::size_t row{}; row != current.ids.size(); ++row) {
        if (angle_types[row] == AngleMeasurementType::global_angle) {
            global_ids.push_back(current.ids[row]);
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

inline std::map<ID, std::pair<IntS, ID>> get_load_gen_status_and_nodes(ValidationContext const& context, Idx scenario) {
    std::map<ID, std::pair<IntS, ID>> result;
    auto const add_component = [&](std::string_view component) {
        auto const fields = std::tuple{typed_field<IntS>("status"), typed_field<ID>("node")};
        auto const data = get_effective_component_data(context, component, fields, scenario);
        auto const& statuses = std::get<0>(data.values);
        auto const& nodes = std::get<1>(data.values);
        for (std::size_t row{}; row != data.ids.size(); ++row) {
            result.try_emplace(data.ids[row], std::pair{statuses[row], nodes[row]});
        }
    };
    add_component("sym_load");
    add_component("sym_gen");
    add_component("asym_load");
    add_component("asym_gen");
    return result;
}

inline std::vector<ID> find_invalid_voltage_regulator_target_ids(std::string_view component,
                                                                 ValidationContext const& context) {
    std::map<ID, LoadGenType> target_types;
    auto const add_component = [&](std::string_view component) {
        auto const fields = std::tuple{typed_field<LoadGenType>("type")};
        auto const data = get_effective_component_data(context, component, fields, na_Idx);
        auto const& types = std::get<0>(data.values);
        for (std::size_t row{}; row != data.ids.size(); ++row) {
            target_types.try_emplace(data.ids[row], types[row]);
        }
    };
    add_component("sym_load");
    add_component("sym_gen");
    add_component("asym_load");
    add_component("asym_gen");

    auto const regulator_fields = std::tuple{typed_field<ID>("regulated_object")};
    auto const regulators = get_effective_component_data(context, component, regulator_fields, na_Idx);
    auto const& targets = std::get<0>(regulators.values);
    std::vector<ID> invalid_ids;
    for (std::size_t row{}; row != regulators.ids.size(); ++row) {
        auto const target = target_types.find(targets[row]);
        if (target != target_types.end() && target->second != LoadGenType::const_pq) {
            invalid_ids.push_back(regulators.ids[row]);
        }
    }
    return invalid_ids;
}

inline std::vector<ID> find_voltage_regulator_u_ref_conflicts(std::string_view component,
                                                              ValidationContext const& context, Idx scenario) {
    std::map<ID, std::set<double>> node_u_refs;
    auto const source_fields =
        std::tuple{typed_field<IntS>("status"), typed_field<double>("u_ref"), typed_field<ID>("node")};
    auto const sources = get_effective_component_data(context, "source", source_fields, scenario);
    auto const& source_statuses = std::get<0>(sources.values);
    auto const& source_u_refs = std::get<1>(sources.values);
    auto const& source_nodes = std::get<2>(sources.values);
    for (std::size_t row{}; row != sources.ids.size(); ++row) {
        if (source_statuses[row] != IntS{0}) {
            node_u_refs[source_nodes[row]].insert(source_u_refs[row]);
        }
    }
    for (auto& [node, values] : node_u_refs) {
        if (values.size() > 1) {
            values.clear();
        }
    }

    auto const appliance_to_node = get_load_gen_status_and_nodes(context, scenario);
    auto const regulator_fields =
        std::tuple{typed_field<IntS>("status"), typed_field<double>("u_ref"), typed_field<ID>("regulated_object")};
    auto const regulators = get_effective_component_data(context, component, regulator_fields, scenario);
    auto const& regulator_statuses = std::get<0>(regulators.values);
    auto const& regulator_u_refs = std::get<1>(regulators.values);
    auto const& regulator_targets = std::get<2>(regulators.values);
    std::map<ID, std::vector<ID>> regulators_by_node;
    for (std::size_t row{}; row != regulators.ids.size(); ++row) {
        if (regulator_statuses[row] == IntS{0}) {
            continue;
        }
        auto const appliance = appliance_to_node.find(regulator_targets[row]);
        if (appliance == appliance_to_node.end() || appliance->second.first == IntS{0}) {
            continue;
        }
        ID const node = appliance->second.second;
        node_u_refs[node].insert(regulator_u_refs[row]);
        regulators_by_node[node].push_back(regulators.ids[row]);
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

inline RuleDefinition make_voltage_regulator_target_type_rule() {
    auto const fields = std::tuple{typed_field<ID>("regulated_object")};
    return detail::make_component_rule(
        RuleCode::invalid_voltage_regulation, fields,
        [](std::string_view component, ValidationContext const& context, Idx) {
            return detail::find_invalid_voltage_regulator_target_ids(component, context);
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
