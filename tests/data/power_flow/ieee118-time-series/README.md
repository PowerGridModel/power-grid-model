<!--
SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>

SPDX-License-Identifier: MPL-2.0
-->

# Validation case: IEEE 118-bus system, 24-hour time series

This is a batch (time-series) version of the [IEEE 118-bus validation case](../ieee118/README.md), as suggested in
issue #984. The input is identical to that case; `update_batch.json` holds 24 hourly scenarios.

## Scenarios

In every hour, all loads (active and reactive power) and the active power of every generator except the slack are
scaled by the same factor, taken from the IEEE Reliability Test System hourly load profile for a winter weekday (in
percent of the daily peak):

`67 63 60 59 59 60 74 86 95 96 96 95 95 95 93 94 99 100 100 96 91 83 73 63`

Source: IEEE RTS Task Force, "IEEE Reliability Test System", IEEE Transactions on Power Apparatus and Systems,
PAS-98(6), 1979, Table 4. The IEEE RTS-96 keeps the same daily profile.

Generator voltage setpoints, branches and shunts are unchanged. The slack source at bus 69 takes the balance. Each
scenario updates `sym_load.p_specified`, `sym_load.q_specified` and `sym_gen.p_specified`.

## Expected output

`sym_output_batch.json` holds, for every hour, the Newton-Raphson power flow solution from a flat start, without
reactive power limits, with voltage angles relative to the slack bus. It was computed with the same independent polar
Newton-Raphson power flow as the base case (NumPy, MATPOWER branch model), solved to a power mismatch below 1e-13 p.u.

Cross-checks over all 24 hours:

- pandapower 3.5.6 (its own MATPOWER converter, Newton-Raphson without reactive power limits) reproduces the solution
  within 1.6e-15 p.u. in magnitude and 8.6e-15 rad in angle.
- PGM's batch Newton-Raphson on this input and update reproduces it within 2.6e-15 p.u. and 5.4e-15 rad.

`sym_output.json` is the base-case (unscaled) solution, the same as in the `ieee118` case.
