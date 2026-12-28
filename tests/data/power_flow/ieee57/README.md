<!--
SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>

SPDX-License-Identifier: MPL-2.0
-->

# Validation case: IEEE 57-bus system

This validation case models the public IEEE 57-bus power-flow test system as a symmetrical Newton-Raphson power-flow
case for Power Grid Model (PGM).

## Source and scope

The source data are the MATPOWER case `case57.m`, the IEEE 57-bus test case converted from the IEEE Common Data Format
of the University of Washington Power Systems Test Case Archive.

- Original archive: https://labs.ece.uw.edu/pstca/pf57/ieee57cdf.txt
- MATPOWER case file: https://github.com/MATPOWER/matpower/blob/master/data/case57.m
- System base power: 100 MVA

The case has 57 buses, 80 branches (63 lines and 17 transformers, 15 of them with an off-nominal ratio, no phase
shifters), 42 loads, 6 voltage-controlled generators, 3 fixed shunts and one slack bus (bus 1).
The expected output validates bus voltage magnitude and angle.

## Conversion to PGM

The conversion follows the [IEEE 14-bus case](../ieee14/README.md), the [IEEE 118-bus case](../ieee118/README.md) and
the [MATPOWER 300-bus case](../matpower-case300/README.md): all nodes have a nominal voltage of 100 kV, which gives an
impedance base of 100 ohm on the 100 MVA system base.
All 80 branches, lines and transformers, are represented by `generic_branch`, with the off-nominal transformer ratio
in `generic_branch.k` (`k = 1` for lines) and the total branch charging susceptance in `generic_branch.b1`.
PQ demands are represented by `sym_load`, fixed shunts by `shunt`.
The 6 generators outside the slack bus are represented by `sym_gen` together with active `voltage_regulator`
components at the generator voltage setpoint, so that Newton-Raphson treats those buses as PV nodes.
Reactive power limits of the generators are not modelled, as in a MATPOWER power flow without `pf.enforce_q_lims`.
The slack generator at bus 1 is represented by a stiff `source` (`sk = 1e40` VA) with `u_ref = 1.04`.

Node ids are the MATPOWER bus numbers.
Lines have ids 10001 to 10063 and transformers 11001 to 11017, each numbered in MATPOWER branch order.
The other components have ids offset by 20000 (loads), 30000 (generators), 40000 (voltage regulators), 50000 (shunts)
and 60000 (source), plus the bus number.

## Expected output

The expected output is the Newton-Raphson power flow solution of `case57` from a flat start, without reactive power
limits, with voltage angles relative to the slack bus, which is at angle 0 in PGM.
It was computed with an independent polar Newton-Raphson power flow in NumPy on the bus admittance matrix built from
the MATPOWER branch model, solved to a power mismatch below 1e-13 p.u.
pandapower 3.3.2, converting the same MATPOWER data with its own converter (`from_ppc`) and solving with
Newton-Raphson without reactive power limits, reproduces this solution within 4e-15 p.u. in magnitude and 8e-16 rad
in angle when solved to 1e-12 MVA (about 2e-12 at pandapower's 1e-10 MVA tolerance). (`case57.m` lists every bus with a base voltage of 0 kV, so the bases were set to 100 kV before the
pandapower conversion; this does not change the per-unit solution.)

The voltages stored in `case57.m` are not used: they are rounded and come from the original archive solution, which
differs from the no-limit solution by up to 0.0098 p.u. in magnitude (bus 46) and 0.77 degrees in angle.
Without reactive power limits, all generators stay within their reactive power limits in this case.

From the default linear start, PGM converges in 5 iterations on this case.
