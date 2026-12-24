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

template <class ValuesTuple> struct EffectiveFieldData {
    std::vector<ID> ids;
    ValuesTuple values;
};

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
inline auto get_effective_field_data(ValidationContext const& context, std::string_view component_name,
                                     FieldsTuple const& fields, Idx scenario_idx) {
    constexpr auto field_count = std::tuple_size_v<FieldsTuple>;
    constexpr auto indices = std::make_index_sequence<field_count>{};

    auto const input_attributes = validation::detail::get_attribute_views(context.get_input(), component_name, fields,
                                                                          ConstDataset::invalid_index);
    auto const input_ids =
        meta_data::get_component_ids_view(context.get_input(), component_name) | std::ranges::to<std::vector<ID>>();
    auto values = materialize_effective_values(input_attributes, fields, input_ids.size(), indices);
    if (scenario_idx == na_Idx) {
        return EffectiveFieldData{.ids = input_ids, .values = std::move(values)};
    }

    auto const update_attributes =
        validation::detail::get_attribute_views(context.get_update(), component_name, fields, scenario_idx);
    if (std::ranges::all_of(update_attributes, [](auto const& attribute) { return attribute.size == 0; })) {
        return EffectiveFieldData{.ids = input_ids, .values = std::move(values)};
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
    return EffectiveFieldData{.ids = input_ids, .values = std::move(values)};
}

template <class Value>
inline std::vector<Value> get_input_values(ConstDataset const& dataset, std::string_view component,
                                           std::string_view field) {
    return meta_data::get_attribute_view(dataset, component, field).template as<Value>() |
           std::ranges::to<std::vector<Value>>();
}

template <class FieldsTuple>
inline auto get_effective_values(ValidationContext const& context, std::string_view component, FieldsTuple fields,
                                 Idx scenario) {
    return get_effective_field_data(context, component, fields, scenario).values;
}

template <class Value>
inline std::vector<Value> get_effective_values(ValidationContext const& context, std::string_view component,
                                               std::string_view field, Idx scenario) {
    auto fields = std::tuple{typed_field<Value>(field)};
    auto values = get_effective_values(context, component, fields, scenario);
    return std::get<0>(values);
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
inline void add_enabled_identical_issues(std::string_view component, ValidationContext const& context, Issues& issues,
                                         Idx scenario, TypedField<Value> value_field, TypedField<Status> status_field) {
    auto const fields = std::tuple{value_field, status_field};
    auto const effective = get_effective_field_data(context, component, fields, scenario);
    add_issue(issues, RuleCode::not_identical, component, validation::detail::get_field_names(fields),
              find_non_identical_ids(std::get<0>(effective.values), std::get<1>(effective.values), effective.ids));
}

inline void add_current_angle_measurement_issues(std::string_view component, ValidationContext const& context,
                                                 Issues& issues) {
    auto const& dataset = context.get_input();
    auto const ids = meta_data::get_component_ids_view(dataset, component) | std::ranges::to<std::vector<ID>>();
    auto const measured_objects = get_input_values<ID>(dataset, component, "measured_object");
    auto const terminal_types = get_input_values<MeasuredTerminalType>(dataset, component, "measured_terminal_type");
    auto const angle_types = get_input_values<AngleMeasurementType>(dataset, component, "angle_measurement_type");

    using Terminal = std::pair<ID, MeasuredTerminalType>;
    std::map<Terminal, std::set<AngleMeasurementType>> terminal_angle_types;
    for (std::size_t row{}; row != ids.size(); ++row) {
        terminal_angle_types[Terminal{measured_objects[row], terminal_types[row]}].insert(angle_types[row]);
    }

    std::vector<ID> invalid_ids;
    for (std::size_t row{}; row != ids.size(); ++row) {
        if (terminal_angle_types.at(Terminal{measured_objects[row], terminal_types[row]}).size() > 1) {
            invalid_ids.push_back(ids[row]);
        }
    }
    add_issue(issues, RuleCode::mixed_current_angle_measurement_type, component,
              std::vector<std::string_view>{"measured_object", "measured_terminal_type", "angle_measurement_type"},
              std::move(invalid_ids));
}

inline void add_mixed_sensor_issues(std::string_view power_component, std::string_view current_component,
                                    ValidationContext const& context, Issues& issues) {
    auto const& dataset = context.get_input();
    auto const power_ids =
        meta_data::get_component_ids_view(dataset, power_component) | std::ranges::to<std::vector<ID>>();
    auto const current_ids =
        meta_data::get_component_ids_view(dataset, current_component) | std::ranges::to<std::vector<ID>>();
    if (power_ids.empty() || current_ids.empty()) {
        return;
    }

    auto const power_objects = get_input_values<ID>(dataset, power_component, "measured_object");
    auto const power_terminal_types =
        get_input_values<MeasuredTerminalType>(dataset, power_component, "measured_terminal_type");
    auto const current_objects = get_input_values<ID>(dataset, current_component, "measured_object");
    auto const current_terminal_types =
        get_input_values<MeasuredTerminalType>(dataset, current_component, "measured_terminal_type");

    using Terminal = std::pair<ID, MeasuredTerminalType>;
    std::set<Terminal> power_terminals;
    for (std::size_t row{}; row != power_ids.size(); ++row) {
        power_terminals.emplace(power_objects[row], power_terminal_types[row]);
    }

    std::set<Terminal> mixed_terminals;
    for (std::size_t row{}; row != current_ids.size(); ++row) {
        Terminal terminal{current_objects[row], current_terminal_types[row]};
        if (power_terminals.contains(terminal)) {
            mixed_terminals.insert(terminal);
        }
    }
    if (mixed_terminals.empty()) {
        return;
    }

    std::vector<QualifiedObject> objects;
    for (std::size_t row{}; row != power_ids.size(); ++row) {
        if (mixed_terminals.contains(Terminal{power_objects[row], power_terminal_types[row]})) {
            objects.push_back({.component = std::string{power_component}, .id = power_ids[row]});
        }
    }
    for (std::size_t row{}; row != current_ids.size(); ++row) {
        if (mixed_terminals.contains(Terminal{current_objects[row], current_terminal_types[row]})) {
            objects.push_back({.component = std::string{current_component}, .id = current_ids[row]});
        }
    }

    add_cross_component_issue(issues, RuleCode::mixed_power_current_sensor,
                              {{.component = std::string{power_component}, .field = "measured_object"},
                               {.component = std::string{power_component}, .field = "measured_terminal_type"},
                               {.component = std::string{current_component}, .field = "measured_object"},
                               {.component = std::string{current_component}, .field = "measured_terminal_type"}},
                              std::move(objects));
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

inline void add_missing_voltage_angle_issues(std::string_view current_component, ValidationContext const& context,
                                             Issues& issues, Idx scenario) {
    auto const ids =
        meta_data::get_component_ids_view(context.get_input(), current_component) | std::ranges::to<std::vector<ID>>();
    auto const angle_types =
        get_input_values<AngleMeasurementType>(context.get_input(), current_component, "angle_measurement_type");
    std::vector<ID> global_ids;
    for (std::size_t row{}; row != ids.size(); ++row) {
        if (angle_types[row] == AngleMeasurementType::global_angle) {
            global_ids.push_back(ids[row]);
        }
    }
    if (global_ids.empty() || has_voltage_angle_measurement(context, scenario)) {
        return;
    }

    std::vector<QualifiedObject> objects;
    for (std::string_view component : {"sym_voltage_sensor", "asym_voltage_sensor"}) {
        for (ID id : meta_data::get_component_ids_view(context.get_input(), component)) {
            objects.push_back({.component = std::string{component}, .id = id});
        }
    }
    for (ID id : global_ids) {
        objects.push_back({.component = std::string{current_component}, .id = id});
    }
    add_cross_component_issue(issues, RuleCode::missing_voltage_angle_measurement,
                              {{.component = std::string{current_component}, .field = "angle_measurement_type"},
                               {.component = "sym_voltage_sensor", .field = "u_angle_measured"},
                               {.component = "asym_voltage_sensor", .field = "u_angle_measured"}},
                              std::move(objects));
}

inline std::map<ID, std::pair<IntS, ID>> get_load_gen_status_and_nodes(ValidationContext const& context, Idx scenario) {
    std::map<ID, std::pair<IntS, ID>> result;
    auto const add_component = [&](std::string_view component) {
        auto const fields = std::tuple{typed_field<IntS>("status")};
        auto const values = get_effective_values(context, component, fields, scenario);
        auto const ids =
            meta_data::get_component_ids_view(context.get_input(), component) | std::ranges::to<std::vector<ID>>();
        auto const nodes = get_input_values<ID>(context.get_input(), component, "node");
        auto const& statuses = std::get<0>(values);
        for (std::size_t row{}; row != statuses.size(); ++row) {
            result.try_emplace(ids[row], std::pair{statuses[row], nodes[row]});
        }
    };
    add_component("sym_load");
    add_component("sym_gen");
    add_component("asym_load");
    add_component("asym_gen");
    return result;
}

inline void add_voltage_regulator_target_type_issues(ValidationContext const& context, Issues& issues, Idx) {
    std::map<ID, LoadGenType> target_types;
    auto const add_component = [&](std::string_view component) {
        auto const ids =
            meta_data::get_component_ids_view(context.get_input(), component) | std::ranges::to<std::vector<ID>>();
        auto const types = get_input_values<LoadGenType>(context.get_input(), component, "type");
        for (std::size_t row{}; row != ids.size(); ++row) {
            target_types.try_emplace(ids[row], types[row]);
        }
    };
    add_component("sym_load");
    add_component("sym_gen");
    add_component("asym_load");
    add_component("asym_gen");

    auto const regulator_ids = meta_data::get_component_ids_view(context.get_input(), "voltage_regulator") |
                               std::ranges::to<std::vector<ID>>();
    auto const targets = get_input_values<ID>(context.get_input(), "voltage_regulator", "regulated_object");
    std::vector<ID> invalid_ids;
    for (std::size_t row{}; row != regulator_ids.size(); ++row) {
        auto const target = target_types.find(targets[row]);
        if (target != target_types.end() && target->second != LoadGenType::const_pq) {
            invalid_ids.push_back(regulator_ids[row]);
        }
    }
    add_issue(issues, RuleCode::invalid_voltage_regulation, "voltage_regulator", "regulated_object",
              std::move(invalid_ids));
}

inline void add_voltage_regulator_u_ref_issues(ValidationContext const& context, Issues& issues, Idx scenario) {
    std::map<ID, std::set<double>> node_u_refs;
    auto const source_fields = std::tuple{typed_field<IntS>("status"), typed_field<double>("u_ref")};
    auto const source_values = get_effective_values(context, "source", source_fields, scenario);
    auto const source_nodes = get_input_values<ID>(context.get_input(), "source", "node");
    for (std::size_t row{}; row != std::get<0>(source_values).size(); ++row) {
        if (std::get<0>(source_values)[row] != IntS{0}) {
            node_u_refs[source_nodes[row]].insert(std::get<1>(source_values)[row]);
        }
    }
    for (auto& [node, values] : node_u_refs) {
        if (values.size() > 1) {
            values.clear();
        }
    }

    auto const appliance_to_node = get_load_gen_status_and_nodes(context, scenario);
    auto const regulator_fields = std::tuple{typed_field<IntS>("status"), typed_field<double>("u_ref")};
    auto const regulator_values = get_effective_values(context, "voltage_regulator", regulator_fields, scenario);
    auto const regulator_ids = meta_data::get_component_ids_view(context.get_input(), "voltage_regulator") |
                               std::ranges::to<std::vector<ID>>();
    auto const regulator_targets = get_input_values<ID>(context.get_input(), "voltage_regulator", "regulated_object");
    std::map<ID, std::vector<ID>> regulators_by_node;
    for (std::size_t row{}; row != regulator_ids.size(); ++row) {
        if (std::get<0>(regulator_values)[row] == IntS{0}) {
            continue;
        }
        auto const appliance = appliance_to_node.find(regulator_targets[row]);
        if (appliance == appliance_to_node.end() || appliance->second.first == IntS{0}) {
            continue;
        }
        ID const node = appliance->second.second;
        node_u_refs[node].insert(std::get<1>(regulator_values)[row]);
        regulators_by_node[node].push_back(regulator_ids[row]);
    }

    std::vector<ID> invalid_ids;
    for (auto const& [node, regulators] : regulators_by_node) {
        if (node_u_refs.at(node).size() > 1) {
            invalid_ids.insert(invalid_ids.end(), regulators.begin(), regulators.end());
        }
    }
    add_issue(issues, RuleCode::invalid_voltage_regulation, "voltage_regulator", "u_ref", std::move(invalid_ids));
}

} // namespace detail

template <class Value, class Status>
inline RuleDefinition
make_enabled_identical_rule(TypedField<Value> value_field, TypedField<Status> status_field,
                            ConditionalValidationType condition = ConditionalValidationType::always) {
    static_assert(requires(Value value) { value != value; }, "Value field must support equality comparison.");
    static_assert(requires(Status status) { status == Status{0}; }, "Status field must be comparable with zero.");
    return {
        .code = RuleCode::not_identical,
        .apply =
            [value_field, status_field](std::string_view component, ValidationContext const& context, Issues& issues,
                                        Idx) {
                detail::add_enabled_identical_issues(component, context, issues, na_Idx, value_field, status_field);
            },
        .condition = condition,
    };
}

template <class Value, class Status>
inline RuleDefinition
make_update_enabled_identical_rule(TypedField<Value> value_field, TypedField<Status> status_field,
                                   ConditionalValidationType condition = ConditionalValidationType::always) {
    static_assert(requires(Value value) { value != value; }, "Value field must support equality comparison.");
    static_assert(requires(Status status) { status == Status{0}; }, "Status field must be comparable with zero.");
    return {
        .code = RuleCode::not_identical,
        .apply =
            [value_field, status_field](std::string_view component, ValidationContext const& context, Issues& issues,
                                        Idx scenario) {
                detail::add_enabled_identical_issues(component, context, issues, scenario, value_field, status_field);
            },
        .condition = condition,
    };
}

inline RuleDefinition make_current_angle_measurement_rule() {
    return {.code = RuleCode::mixed_current_angle_measurement_type,
            .apply = [](std::string_view component, ValidationContext const& context, Issues& issues,
                        Idx) { detail::add_current_angle_measurement_issues(component, context, issues); },
            .condition = ConditionalValidationType::only_state_estimation};
}

inline RuleDefinition make_mixed_sensor_rule() {
    return {.code = RuleCode::mixed_power_current_sensor,
            .apply =
                [](std::string_view component, ValidationContext const& context, Issues& issues, Idx) {
                    detail::add_mixed_sensor_issues(component, "sym_current_sensor", context, issues);
                    detail::add_mixed_sensor_issues(component, "asym_current_sensor", context, issues);
                },
            .condition = ConditionalValidationType::only_state_estimation};
}

inline RuleDefinition make_global_current_voltage_angle_rule() {
    return {
        .code = RuleCode::missing_voltage_angle_measurement,
        .apply = [](std::string_view component, ValidationContext const& context, Issues& issues,
                    Idx scenario) { detail::add_missing_voltage_angle_issues(component, context, issues, scenario); },
        .condition = ConditionalValidationType::only_state_estimation};
}

inline RuleDefinition make_voltage_regulator_target_type_rule() {
    return {.code = RuleCode::invalid_voltage_regulation,
            .apply = [](std::string_view, ValidationContext const& context, Issues& issues, Idx scenario) {
                detail::add_voltage_regulator_target_type_issues(context, issues, scenario);
            }};
}

inline RuleDefinition make_voltage_regulator_u_ref_rule() {
    return {.code = RuleCode::invalid_voltage_regulation,
            .apply = [](std::string_view, ValidationContext const& context, Issues& issues, Idx scenario) {
                detail::add_voltage_regulator_u_ref_issues(context, issues, scenario);
            }};
}

} // namespace power_grid_model::validation::specialized
