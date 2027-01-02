<!--
SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>

SPDX-License-Identifier: MPL-2.0
-->

# Validation case: IEEE 118-bus state estimation with exact measurements, no voltage angles

This validation case runs symmetrical state estimation on the IEEE 118-bus system with exact measurements taken
from its power flow solution, but the voltage sensors measure magnitude only. The voltage angles are not
measured.

The network, its sources and its loads are the same as in the merged
[IEEE 118-bus power flow case](../../power_flow/ieee118/README.md).

## Input data

The input is `tests/data/power_flow/ieee118/input.json` plus two sensor arrays, built by
`make_ieee118_se.py` in the script repository:

- A power flow is solved with Power Grid Model Newton-Raphson at `error_tolerance = 1e-12`.
- One `sym_voltage_sensor` is added on every node (118 sensors) with `u_sigma = 1` V and the solved node voltage
  magnitude in `u_measured`. `u_angle_measured` is not set.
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

## Tolerances and iterative linear behavior

`params.json` runs `newton_raphson` with `rtol = 1e-8` and `atol = 1e-8`.
With the script, its largest errors are 4.552e-15 pu in magnitude and 3.803e-15 rad in angle.

`params.json` also runs `iterative_linear`, because `max_iterations` is a supported calculation argument. For
`iterative_linear` the case sets `max_iterations = 300` and uses `rtol = 1e-5` and `atol = 1e-5` through
`extra_params`. With these settings its largest errors from the script run are 8.093e-9 pu in magnitude and
4.248e-7 rad in angle. Existing state estimation cases use 1e-5 as well.

Without `max_iterations`, `iterative_linear` raises `IterationDiverge` after the default 20 iterations, with a
max deviation of 0.0023776909897318416 at error tolerance 1e-8. [Issue #1782](https://github.com/PowerGridModel/power-grid-model/issues/1782)
reports that at error tolerance 1e-8 it needs 287 iterations and that the error falls by only about 100 times per
100 iterations on this meshed grid. This is the behavior the issue asks to document.
