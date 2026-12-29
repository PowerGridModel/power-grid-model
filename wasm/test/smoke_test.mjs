// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

// Smoke test of the WebAssembly build in Node.
//
//   node wasm/test/smoke_test.mjs <dist-dir> <tests/data/power_flow>
//
// 1. runs the symmetric power flow validation cases and compares with the reference output
//    (same tolerance rules as tests/unit/utils.py::compare_result)
// 2. checks that C++ exceptions surface as PgmError (i.e. exception handling works in Wasm)
// 3. runs the demo grid and checks it behaves physically

import { existsSync, readdirSync, readFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { pathToFileURL } from "node:url";

const [distDir, casesDir] = process.argv.slice(2).map((p) => resolve(p));
const importDist = (file) => import(pathToFileURL(join(distDir, file)).href);
const { loadPowerGridModel, CalculationMethod, PgmError } = await importDist("pgm.mjs");
const grid = await importDist("grid.mjs");

const pgm = await loadPowerGridModel();
console.log(`power-grid-model ${pgm.version} (WebAssembly)`);

let failures = 0;
const fail = (message) => {
  failures += 1;
  console.error(`  FAIL ${message}`);
};

// --- 1. validation cases -----------------------------------------------------

const SUPPORTED_PARAMS = new Set(["calculation_method", "rtol", "atol"]);

function rowsOf(dataset, component) {
  const attributes = dataset.attributes?.[component];
  return dataset.data[component].map((row) =>
    Array.isArray(row) ? Object.fromEntries(attributes.map((a, i) => [a, row[i]])) : row,
  );
}

function atolFor(atol, attribute) {
  if (typeof atol === "number") return atol;
  for (const [pattern, tolerance] of Object.entries(atol)) {
    if (pattern !== "default" && new RegExp(`^(?:${pattern})$`).test(attribute)) return tolerance;
  }
  return atol.default;
}

const isNull = (v) => v === null || v === undefined || Number.isNaN(v);

// Symmetric output only (scalar attributes), like compare_result for sym_output:
// - u_angle is normalized to the first entry (any global angle shift is acceptable)
// - *_angle attributes are compared as phasors together with their magnitude
function compare(actual, expected, rtol, atol) {
  const errors = [];
  for (const component of Object.keys(expected.data)) {
    const expectedRows = rowsOf(expected, component);
    const actualRows = actual[component];
    if (actualRows === undefined || actualRows.length !== expectedRows.length) {
      errors.push(`${component}: expected ${expectedRows.length} rows, got ${actualRows?.length}`);
      continue;
    }
    const attributes = new Set(expectedRows.flatMap((row) => Object.keys(row)));
    attributes.delete("id");
    for (const attribute of attributes) {
      const expectedCol = expectedRows.map((row) => row[attribute]);
      if (expectedCol.every(isNull)) continue;
      let actualCol = actualRows.map((row) => row[attribute]);
      const check = (a, e) => Math.abs(a - e) <= atolFor(atol, attribute) + rtol * Math.abs(e);
      let expectedVals = expectedCol;

      if (attribute.endsWith("_angle")) {
        const magnitude = attribute.slice(0, -"_angle".length);
        const expectedMag = expectedRows.map((row) => row[magnitude]);
        if (expectedMag.every(isNull)) continue;
        const actualMag = actualRows.map((row) => row[magnitude]);
        if (attribute === "u_angle") {
          const [a0, e0] = [actualCol[0], expectedCol[0]];
          actualCol = actualCol.map((a) => a - a0);
          expectedVals = expectedCol.map((e) => e - e0);
        }
        const phasorCheck = (i) => (a, e) => {
          const [ma, me] = [actualMag[i], expectedMag[i]];
          const diff = Math.hypot(ma * Math.cos(a) - me * Math.cos(e), ma * Math.sin(a) - me * Math.sin(e));
          return diff <= atolFor(atol, attribute) + rtol * Math.abs(me);
        };
        expectedVals.forEach((e, i) => {
          if (isNull(expectedCol[i]) || isNull(expectedMag[i])) return;
          if (!phasorCheck(i)(actualCol[i], e)) {
            errors.push(`${component}[${i}].${attribute}: actual ${actualCol[i]}, expected ${e} (normalized)`);
          }
        });
        continue;
      }

      expectedVals.forEach((e, i) => {
        if (isNull(e)) return;
        if (!check(actualCol[i], e)) errors.push(`${component}[${i}].${attribute}: actual ${actualCol[i]}, expected ${e}`);
      });
    }
  }
  return errors;
}

let passed = 0;
let skipped = 0;
for (const name of readdirSync(casesDir).sort()) {
  const dir = join(casesDir, name);
  const files = ["input.json", "sym_output.json", "params.json"].map((f) => join(dir, f));
  if (!files.every(existsSync)) continue;
  const params = JSON.parse(readFileSync(files[2], "utf8"));
  const unsupported = Object.keys(params).filter((k) => !SUPPORTED_PARAMS.has(k));
  if (unsupported.length > 0) {
    skipped += 1;
    console.log(`  skip ${name} (params: ${unsupported.join(", ")})`);
    continue;
  }
  const input = readFileSync(files[0], "utf8");
  const expected = JSON.parse(readFileSync(files[1], "utf8"));
  const methods = [params.calculation_method].flat();
  for (const method of methods) {
    if (!(method in CalculationMethod)) {
      fail(`${name} [${method}]: unknown calculation method`);
      continue;
    }
    let model;
    try {
      model = pgm.createModelFromJson(input);
      const actual = model.calculate({ calculationMethod: method });
      const errors = compare(actual, expected, params.rtol, params.atol);
      if (errors.length > 0) {
        fail(`${name} [${method}]:\n      ${errors.slice(0, 5).join("\n      ")}`);
      } else {
        passed += 1;
        console.log(`  ok   ${name} [${method}]`);
      }
    } catch (e) {
      fail(`${name} [${method}]: ${e.message}`);
    } finally {
      model?.destroy();
    }
  }
}
console.log(`validation cases: ${passed} passed, ${failures} failed, ${skipped} skipped`);
if (passed === 0) fail("no validation case was run");

// --- 2. errors propagate as PgmError ------------------------------------------

try {
  pgm.createModel({
    node: [{ id: 1, u_rated: 10e3 }],
    line: [{ id: 2, from_node: 1, to_node: 99, from_status: 1, to_status: 1, r1: 1, x1: 1, c1: 0, tan1: 0 }],
  });
  fail("invalid input did not raise an error");
} catch (e) {
  if (e instanceof PgmError) console.log(`  ok   invalid input raises PgmError (${e.code}): ${e.message.split("\n")[0]}`);
  else fail(`invalid input raised ${e}`);
}

// --- 3. demo grid ------------------------------------------------------------

const model = pgm.createModel(grid.inputData());
// negative p is generation: voltage must fall monotonically with p, and the spur
// loading must grow with |p| on both sides of zero
let previous = null;
for (const p of [-8e6, -4e6, 0, 4e6, 8e6]) {
  model.update(grid.loadUpdate(p));
  const result = model.calculate({ output: { node: ["id", "u_pu"], line: ["id", "loading"] } });
  const u6 = result.node.find((n) => n.id === 6).u_pu;
  const spurLoading = result.line.find((l) => l.id === 106).loading;
  console.log(`  demo p=${(p / 1e6).toFixed(0)} MW: u(N6)=${u6.toFixed(4)} pu, loading(106)=${(100 * spurLoading).toFixed(1)} %`);
  if (!(u6 > 0.7 && u6 < 1.3)) fail(`demo grid: implausible voltage ${u6}`);
  if (previous) {
    if (!(u6 < previous.u6)) fail("demo grid: more load should mean lower voltage");
    const fartherFromZero = Math.abs(p) > Math.abs(previous.p);
    if (fartherFromZero !== spurLoading > previous.spurLoading) {
      fail("demo grid: more power (either direction) should mean higher loading");
    }
  }
  previous = { p, u6, spurLoading };
}
model.destroy();

if (failures > 0) {
  console.error(`${failures} failure(s)`);
  process.exit(1);
}
console.log("smoke test passed");
