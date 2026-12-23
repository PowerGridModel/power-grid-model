// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

// Browser demo: a tiny grid drawn in SVG; a slider changes one load, and every change
// runs a Newton-Raphson power flow in WebAssembly and recolors buses and lines.

import { loadPowerGridModel } from "./pgm.mjs";
import * as grid from "./grid.mjs";

const SVG_NS = "http://www.w3.org/2000/svg";
const $ = (id) => document.getElementById(id);

// --- color scales ---------------------------------------------------------------

// low voltage blue, nominal green, high voltage red
const VOLTAGE_STOPS = [
  [0.9, "#1f4fa3"],
  [0.95, "#4a9be0"],
  [1.0, "#27ae60"],
  [1.05, "#e67e22"],
  [1.1, "#c0392b"],
];
const LOADING_STOPS = [
  [0.0, "#27ae60"],
  [0.5, "#9bc53d"],
  [0.8, "#f1c40f"],
  [1.0, "#e74c3c"],
  [1.2, "#7b1010"],
];

function hexToRgb(hex) {
  const v = parseInt(hex.slice(1), 16);
  return [(v >> 16) & 255, (v >> 8) & 255, v & 255];
}

function colorScale(stops) {
  const rgbStops = stops.map(([x, c]) => [x, hexToRgb(c)]);
  const scale = (value) => {
    if (!Number.isFinite(value)) return "#888888";
    const [first, last] = [rgbStops[0], rgbStops.at(-1)];
    if (value <= first[0]) return `rgb(${first[1]})`;
    if (value >= last[0]) return `rgb(${last[1]})`;
    const i = rgbStops.findIndex(([x]) => x > value);
    const [[x0, c0], [x1, c1]] = [rgbStops[i - 1], rgbStops[i]];
    const t = (value - x0) / (x1 - x0);
    return `rgb(${c0.map((c, k) => Math.round(c + t * (c1[k] - c)))})`;
  };
  const [min, max] = [stops[0][0], stops.at(-1)[0]];
  scale.gradient = `linear-gradient(to right, ${stops
    .map(([x, c]) => `${c} ${(((x - min) / (max - min)) * 100).toFixed(1)}%`)
    .join(", ")})`;
  return scale;
}

const voltageColor = colorScale(VOLTAGE_STOPS);
const loadingColor = colorScale(LOADING_STOPS);
$("voltage-bar").style.background = voltageColor.gradient;
$("loading-bar").style.background = loadingColor.gradient;

// --- drawing ------------------------------------------------------------------------

function el(name, attributes = {}, parent = null, text = null) {
  const node = document.createElementNS(SVG_NS, name);
  for (const [k, v] of Object.entries(attributes)) node.setAttribute(k, v);
  if (text !== null) node.textContent = text;
  parent?.appendChild(node);
  return node;
}

/** Text with a rounded background pill that resizes with its content. */
function pillLabel(parent, x, y, className = "value") {
  const group = el("g", {}, parent);
  const rect = el("rect", { class: "pill", rx: 6, ry: 6 }, group);
  const text = el("text", { x, y, "text-anchor": "middle", "dominant-baseline": "central", class: className }, group);
  return {
    set(value) {
      text.textContent = value;
      const box = text.getBBox();
      rect.setAttribute("x", box.x - 6);
      rect.setAttribute("y", box.y - 3);
      rect.setAttribute("width", box.width + 12);
      rect.setAttribute("height", box.height + 6);
    },
  };
}

const nodeById = new Map(grid.nodes.map((n) => [n.id, n]));
const svg = $("grid");
const layers = { wires: el("g", {}, svg), lines: el("g", {}, svg), nodes: el("g", {}, svg), labels: el("g", {}, svg) };
const view = { lines: new Map(), nodes: new Map(), adjustableLoad: null };

// lines
for (const line of grid.lines) {
  const [a, b] = [nodeById.get(line.from_node), nodeById.get(line.to_node)];
  const shape = el("line", { x1: a.x, y1: a.y, x2: b.x, y2: b.y, "stroke-linecap": "round" }, layers.lines);
  const tooltip = el("title", {}, shape);
  const label = pillLabel(layers.labels, (a.x + b.x) / 2, (a.y + b.y) / 2);
  view.lines.set(line.id, { shape, tooltip, label, line });
}

// source next to its node
for (const source of grid.sources) {
  const n = nodeById.get(source.node);
  const [sx, sy] = [n.x - 70, n.y];
  el("line", { x1: sx, y1: sy, x2: n.x, y2: n.y, stroke: "var(--wire)", "stroke-width": 3 }, layers.wires);
  el("circle", { cx: sx, cy: sy, r: 20, fill: "var(--card)", stroke: "var(--text)", "stroke-width": 2 }, layers.nodes);
  el("path", { d: `M ${sx - 11} ${sy} q 5.5 -10 11 0 t 11 0`, fill: "none", stroke: "var(--text)", "stroke-width": 2 }, layers.nodes);
  el("text", { x: sx, y: sy + 38, "text-anchor": "middle", class: "muted" }, layers.labels, "Grid infeed");
}

// loads: arrows pointing away from the node (up on the top row, down on the bottom row)
for (const load of grid.loads) {
  const n = nodeById.get(load.node);
  const direction = n.y < 230 ? -1 : 1;
  const [x, y0, y1] = [n.x + 46, n.y, n.y + direction * 52];
  const adjustable = load.id === grid.ADJUSTABLE_LOAD_ID;
  const stroke = adjustable ? "var(--accent)" : "var(--wire)";
  el("path", { d: `M ${n.x} ${y0} H ${x} V ${y1}`, fill: "none", stroke, "stroke-width": adjustable ? 3 : 2 }, layers.wires);
  // the arrowhead points away from the node for consumption, towards it for generation
  const arrowhead = (p) => {
    const [base, tip] = p >= 0 ? [y1, y1 + direction * 12] : [y1 + direction * 12, y1];
    return `M ${x - 7} ${base} L ${x + 7} ${base} L ${x} ${tip} Z`;
  };
  const head = el("path", { d: arrowhead(load.p_specified), fill: stroke }, layers.wires);
  const text = el(
    "text",
    { x: x + 12, y: y1 - direction * 8, class: adjustable ? "adjustable" : "muted" },
    layers.labels,
    `${(load.p_specified / 1e6).toFixed(1)} MW`,
  );
  if (adjustable) {
    view.adjustableLoad = {
      set(pMw) {
        text.textContent = `${pMw < 0 ? "−" : ""}${Math.abs(pMw).toFixed(2)} MW`;
        head.setAttribute("d", arrowhead(pMw));
      },
    };
  }
}

// buses
for (const n of grid.nodes) {
  const shape = el("circle", { cx: n.x, cy: n.y, r: 15, stroke: "var(--text)", "stroke-width": 2 }, layers.nodes);
  const tooltip = el("title", {}, shape);
  const below = n.y >= 230 || n.id === 1;
  el("text", { x: n.x, y: n.y + (below ? 34 : -27), "text-anchor": "middle", class: "muted" }, layers.labels, n.label);
  const label = pillLabel(layers.labels, n.x, n.y + (below ? 56 : -50));
  view.nodes.set(n.id, { shape, tooltip, label, node: n });
}

// --- calculation --------------------------------------------------------------------

function render(result, calcTime) {
  for (const r of result.node) {
    const v = view.nodes.get(r.id);
    v.shape.setAttribute("fill", voltageColor(r.u_pu));
    v.label.set(`${r.u_pu.toFixed(3)} pu`);
    v.tooltip.textContent = `${v.node.label}: ${r.u_pu.toFixed(4)} pu (${(r.u / 1e3).toFixed(2)} kV)`;
  }
  for (const r of result.line) {
    const v = view.lines.get(r.id);
    v.shape.setAttribute("stroke", loadingColor(r.loading));
    v.shape.setAttribute("stroke-width", 4 + 6 * Math.min(r.loading, 1.5));
    v.label.set(`${(100 * r.loading).toFixed(0)} %`);
    v.tooltip.textContent =
      `Line ${r.id}: loading ${(100 * r.loading).toFixed(1)} %, ` +
      `P ${(Math.abs(r.p_from) / 1e6).toFixed(2)} MW, I ${Math.max(r.i_from, r.i_to).toFixed(0)} A`;
  }
  const minVoltage = Math.min(...result.node.map((r) => r.u_pu));
  const maxLoading = Math.max(...result.line.map((r) => r.loading));
  $("calc-time").textContent = `${calcTime.toFixed(2)} ms`;
  $("min-voltage").textContent = `${minVoltage.toFixed(3)} pu`;
  $("max-loading").textContent = `${(100 * maxLoading).toFixed(0)} %`;
}

function showError(message) {
  $("status").innerHTML = "";
  const span = document.createElement("span");
  span.className = "error";
  span.textContent = message;
  $("status").appendChild(span);
}

try {
  const pgm = await loadPowerGridModel();
  const model = pgm.createModel(grid.inputData());
  const slider = $("load");
  const output = { node: ["id", "u_pu", "u"], line: ["id", "loading", "p_from", "i_from", "i_to"] };

  const update = () => {
    const pMw = Number(slider.value);
    $("load-value").textContent = `${pMw.toFixed(2)} MW`;
    view.adjustableLoad.set(pMw);
    try {
      const t0 = performance.now();
      model.update(grid.loadUpdate(pMw * 1e6));
      const result = model.calculate({ calculationMethod: "newton_raphson", output });
      render(result, performance.now() - t0);
      $("status").textContent = `power-grid-model ${pgm.version} · Newton-Raphson power flow, computed in WebAssembly`;
    } catch (e) {
      showError(`Calculation failed: ${e.message}`);
    }
  };

  const initialLoad = new URLSearchParams(location.search).get("p"); // e.g. index.html?p=7 (MW)
  if (initialLoad !== null) slider.value = initialLoad;
  slider.addEventListener("input", update);
  slider.disabled = false;
  update();
} catch (e) {
  showError(`Could not start: ${e.message}`);
  console.error(e);
}
