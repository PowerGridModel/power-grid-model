// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "components/asym_line.hpp"
#include "components/current_sensor.hpp"
#include "components/fault.hpp"
#include "components/generic_branch.hpp"
#include "components/line.hpp"
#include "components/link.hpp"
#include "components/load_gen.hpp"
#include "components/node.hpp"
#include "components/power_sensor.hpp"
#include "components/shunt.hpp"
#include "components/source.hpp"
#include "components/three_winding_transformer.hpp"
#include "components/transformer.hpp"
#include "components/transformer_tap_regulator.hpp"
#include "components/voltage_regulator.hpp"
#include "components/voltage_sensor.hpp"
#include "registry.hpp"

namespace power_grid_model::validation {

inline ValidationRegistry const& default_registry() {
    using namespace components;
    static ValidationRegistry const registry{
        node_rule_table(),
        link_rule_table(),
        line_rule_table(),
        transformer_rule_table(),
        generic_branch_rule_table(),
        asym_line_rule_table(),
        three_winding_transformer_rule_table(),
        source_rule_table(),
        sym_load_rule_table(),
        asym_load_rule_table(),
        sym_gen_rule_table(),
        asym_gen_rule_table(),
        shunt_rule_table(),
        sym_voltage_sensor_rule_table(),
        asym_voltage_sensor_rule_table(),
        sym_power_sensor_rule_table(),
        asym_power_sensor_rule_table(),
        sym_current_sensor_rule_table(),
        asym_current_sensor_rule_table(),
        fault_rule_table(),
        transformer_tap_regulator_rule_table(),
        voltage_regulator_rule_table(),
    };
    return registry;
}

} // namespace power_grid_model::validation
