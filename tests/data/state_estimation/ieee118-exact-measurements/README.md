<!--
SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>

SPDX-License-Identifier: MPL-2.0
-->

# Validation case: IEEE 118-bus state estimation with exact measurements

This validation case runs symmetrical state estimation on the IEEE 118-bus system with exact measurements taken
from its power flow solution. The state estimator must reproduce the power flow solution.

The network, its sources and its loads are the same as in the merged
[IEEE 118-bus power flow case](../../power_flow/ieee118/README.md).

## Input data

The input is `tests/data/power_flow/ieee118/input.json` plus two sensor arrays, built by
`make_ieee118_se.py` in the script repository:

- A power flow is solved with Power Grid Model Newton-Raphson at `error_tolerance = 1e-12`.
- One `sym_voltage_sensor` is added on every node (118 sensors) with `u_sigma = 1` V, the solved node voltage
  magnitude in `u_measured` and the solved node voltage angle in `u_angle_measured`.
- One `sym_power_sensor` is added for every `sym_load` (99), every `sym_gen` (53) and the `source` (1), in total
  153 sensors. Each sensor has `power_sigma = 1e3` VA, the matching `measured_terminal_type` (load, generator or
  source) and the solved active and reactive power in `p_measured` and `q_measured`.
- Sensor ids start at 60070, after the largest id in the power flow input.

This is the sensor setup of [issue #1782](https://github.com/PowerGridModel/power-grid-model/issues/1782).

## Expected output

The expected output holds the node voltage magnitude (`u`, `u_pu`) and angle (`u_angle`) of the power flow
solution, with `id` and `energized`, as in the other state estimation cases. Its distance to the node output of
the merged power flow case (`tests/data/power_flow/ieee118/sym_output.json`) is at most 2.554e-15 pu and
4.080e-15 rad.

## Tolerances

`params.json` runs both `iterative_linear` and `newton_raphson` with `rtol = 1e-8` and `atol = 1e-8`.
The largest errors from the script run are:

| method | max abs. error u_pu | max abs. error u_angle |
|---|---|---|
| newton_raphson | 3.886e-15 pu | 2.526e-15 rad |
| iterative_linear | 4.974e-14 pu | 2.062e-14 rad |

The generator script is in the separate script repository at
`C:/Users/sehaj/pgm-ieee118-scripts/make_ieee118_se.py` and is not part of this repository.
