// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../../auxiliary/input.hpp"
#include "../../auxiliary/update.hpp"
#include "../../common/common.hpp"
#include "../../common/enum.hpp"
#include "../context.hpp"
#include "../registry.hpp"
#include "../rule_adapters.hpp"
#include "../rules.hpp"

#include <array>
#include <string_view>
#include <vector>

namespace power_grid_model::validation::components {
namespace detail {
template <symmetry_tag sym> inline std::vector<RuleDefinition> load_gen_input_rule_table() {
    using namespace std::string_view_literals;
    using ConditionalValidationType::only_power_flow;

    static constexpr std::array node_components{"node"sv};
    return {make_input_rule(typed_field<decltype(LoadGenInput<sym>::node)>("node"), rules::is_required),
            make_valid_id_rule(typed_field<decltype(LoadGenInput<sym>::node)>("node"), node_components),
            make_input_rule(typed_field<decltype(LoadGenInput<sym>::status)>("status"), rules::is_required),
            make_input_rule(typed_field<decltype(LoadGenInput<sym>::status)>("status"), rules::is_boolean),
            make_input_rule(typed_field<decltype(LoadGenInput<sym>::type)>("type"), rules::is_required),
            make_input_rule(typed_field<decltype(LoadGenInput<sym>::type)>("type"), rules::is_enum<LoadGenType>),
            make_input_rule(typed_field<decltype(LoadGenInput<sym>::p_specified)>("p_specified"), rules::is_required,
                            only_power_flow),
            make_input_rule(typed_field<decltype(LoadGenInput<sym>::p_specified)>("p_specified"), rules::is_finite),
            make_input_rule(typed_field<decltype(LoadGenInput<sym>::q_specified)>("q_specified"), rules::is_required,
                            only_power_flow),
            make_input_rule(typed_field<decltype(LoadGenInput<sym>::q_specified)>("q_specified"), rules::is_finite)};
}

template <symmetry_tag sym> inline std::vector<RuleDefinition> load_gen_batch_rules() {
    return {make_update_rule(typed_field<decltype(LoadGenUpdate<sym>::status)>("status"), rules::is_boolean),
            make_update_rule(typed_field<decltype(LoadGenUpdate<sym>::p_specified)>("p_specified"), rules::is_finite),
            make_update_rule(typed_field<decltype(LoadGenUpdate<sym>::q_specified)>("q_specified"), rules::is_finite)};
}

template <symmetry_tag sym> inline ComponentRules load_gen_rule_table(std::string_view component) {
    return ComponentRules{.component = component,
                          .input_rules = detail::load_gen_input_rule_table<sym>(),
                          .batch_rules = detail::load_gen_batch_rules<sym>()};
}
} // namespace detail

inline ComponentRules const& sym_load_rule_table() {
    static ComponentRules const component_rules{detail::load_gen_rule_table<symmetric_t>("sym_load")};
    return component_rules;
}

inline ComponentRules const& asym_load_rule_table() {
    static ComponentRules const component_rules{detail::load_gen_rule_table<asymmetric_t>("asym_load")};
    return component_rules;
}

inline ComponentRules const& sym_gen_rule_table() {
    static ComponentRules const component_rules{detail::load_gen_rule_table<symmetric_t>("sym_gen")};
    return component_rules;
}

inline ComponentRules const& asym_gen_rule_table() {
    static ComponentRules const component_rules{detail::load_gen_rule_table<asymmetric_t>("asym_gen")};
    return component_rules;
}

} // namespace power_grid_model::validation::components
