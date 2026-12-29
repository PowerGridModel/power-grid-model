// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

// Tiny 10 kV demo grid: a meshed ring fed by one source, plus a long radial
// spur ending in the adjustable load. Coordinates are SVG positions.

export const ADJUSTABLE_LOAD_ID = 205;
export const POWER_FACTOR_Q_OVER_P = 0.2;

export const nodes = [
  { id: 1, u_rated: 10.5e3, x: 110, y: 230, label: "Substation" },
  { id: 2, u_rated: 10.5e3, x: 330, y: 110, label: "N2" },
  { id: 3, u_rated: 10.5e3, x: 560, y: 110, label: "N3" },
  { id: 4, u_rated: 10.5e3, x: 560, y: 350, label: "N4" },
  { id: 5, u_rated: 10.5e3, x: 330, y: 350, label: "N5" },
  { id: 6, u_rated: 10.5e3, x: 820, y: 110, label: "N6" },
];

const cable = { r1: 0.25, x1: 0.2, c1: 0.6e-6, tan1: 0.0, i_n: 400.0 };
const spur = { r1: 0.8, x1: 0.5, c1: 0.9e-6, tan1: 0.0, i_n: 300.0 };

export const lines = [
  { id: 101, from_node: 1, to_node: 2, ...cable },
  { id: 102, from_node: 2, to_node: 3, ...cable },
  { id: 103, from_node: 3, to_node: 4, ...cable },
  { id: 104, from_node: 4, to_node: 5, ...cable },
  { id: 105, from_node: 5, to_node: 1, ...cable },
  { id: 106, from_node: 3, to_node: 6, ...spur },
].map((line) => ({ ...line, from_status: 1, to_status: 1 }));

export const loads = [
  { id: 201, node: 2, p_specified: 0.8e6 },
  { id: 202, node: 3, p_specified: 1.0e6 },
  { id: 203, node: 4, p_specified: 0.6e6 },
  { id: 204, node: 5, p_specified: 0.5e6 },
  { id: ADJUSTABLE_LOAD_ID, node: 6, p_specified: 2.0e6 },
].map((load) => ({ ...load, status: 1, type: 0, q_specified: load.p_specified * POWER_FACTOR_Q_OVER_P }));

export const sources = [{ id: 301, node: 1, status: 1, u_ref: 1.03, sk: 200e6 }];

/** Input dataset for the C API (only attributes the C API knows about). */
export function inputData() {
  return {
    node: nodes.map(({ id, u_rated }) => ({ id, u_rated })),
    line: lines,
    sym_load: loads,
    source: sources,
  };
}

/** Update dataset that sets the adjustable load to p (W). */
export function loadUpdate(p) {
  return { sym_load: [{ id: ADJUSTABLE_LOAD_ID, p_specified: p, q_specified: p * POWER_FACTOR_Q_OVER_P }] };
}
