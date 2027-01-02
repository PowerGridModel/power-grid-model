<!--
SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>

SPDX-License-Identifier: MPL-2.0
-->

# Validation case: IEEE 14-bus system

This validation case models the public IEEE 14-bus power-flow test system as a symmetrical power-flow case for Power Grid Model (PGM).

## Source and scope

The source data are the IEEE 14-bus test case from the University of Washington Power Systems Test Case Archive, distributed in IEEE Common Data Format. The tabular values used for the conversion are the CC0 `caseformat/ieee14` representation, while the expected voltage magnitudes and angles are taken from a public PSS/E RAW representation of the same IEEE 14-bus solution.

- Original archive[https://labs.ece.uw.edu/pstca/pf14/ieee14cdf.txt]
- Tabular conversion (version 2)-[https://github.com/caseformat/ieee14/commit/a9e12bb3f08037785631e0a5e5006b07e01e05c9]
- Reference solution[https://github.com/ITI/models/blob/1d0d1e137dccb01f7f5e5c442c8acf35ce17d474/electric-grid/physical/reference/ieee-14bus/models/ieee-14-bus.raw]
- System base power: 100 MVA

The expected output validates bus voltage magnitude and angle. The reference solution provides five decimal places for voltage magnitude and four decimal places for voltage angle in degrees.

## Conversion to PGM

The tabular case does not provide physical nominal bus voltages (`BASE_KV` is zero). A common nominal voltage of 100 kV is therefore used for all PGM nodes. This does not change the per-unit power-flow solution when all per-unit network quantities are converted consistently.

With a 100 MVA source base and 100 kV nominal voltage, the impedance base is 100 ohm. Branch series resistance and reactance are converted from per unit to ohm with this base. IEEE branch charging susceptance is provided as the total branch value through `generic_branch.b1`; PGM accounts for its distribution across the branch ends. Off-nominal transformer ratios are represented by `generic_branch.k`.

PQ demands are represented by `sym_load`. The slack bus is represented by a stiff `source` at bus 1. Generators at buses 2, 3, 6, and 8 are represented by `sym_gen` together with active `voltage_regulator` components so that Newton-Raphson treats those buses as voltage-controlled PV nodes. The fixed shunt at bus 9 is represented by a `shunt`.

The expected output intentionally focuses on bus voltage magnitude and angle for this first validation case; generator reactive power and branch power-flow values are outside its scope.

A second variant of the test system is converted to PGM using individual components i.e., `line`, `transformer`, `three_winding_transformer`. This variant omits virtual bus 7, as the three-winding transformer is represented with a single `three_winding_transformer` component instead of 3 individual branches.
