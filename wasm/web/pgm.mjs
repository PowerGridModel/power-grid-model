// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

// Thin JavaScript wrapper around the power-grid-model C API compiled to WebAssembly.
//
// Data is exchanged as plain objects: { component: [ { attribute: value, ... }, ... ] }.
// Buffer layouts are never hardcoded: every buffer is created, filled and read through
// the C API meta data (PGM_create_buffer / PGM_buffer_set_value / PGM_buffer_get_value).
//
// PGM_Idx is int64_t, which crosses the WebAssembly boundary as a JavaScript BigInt.

import createPowerGridModelModule from "./power_grid_model.mjs";

export const CalculationType = { power_flow: 0, state_estimation: 1, short_circuit: 2 };
export const CalculationMethod = {
  default: -128,
  linear: 0,
  newton_raphson: 1,
  iterative_linear: 2,
  iterative_current: 3,
  linear_current: 4,
};
const OutputDataset = { power_flow: "output", state_estimation: "output", short_circuit: "sc_output" };
const SerializationFormat = { json: 0, msgpack: 1 };
const CType = { int32: 0, int8: 1, double: 2, double3: 3 };
const CTypeSize = { [CType.int32]: 4, [CType.int8]: 1, [CType.double]: 8, [CType.double3]: 24 };
const NULL = 0;

export class PgmError extends Error {
  constructor(code, message) {
    super(message);
    this.name = "PgmError";
    this.code = code;
  }
}

/** Load the WebAssembly module and return a ready-to-use library object. */
export async function loadPowerGridModel(moduleOptions = {}) {
  const module = await createPowerGridModelModule(moduleOptions);
  return new PowerGridModelLibrary(module);
}

class PowerGridModelLibrary {
  constructor(module) {
    this.m = module;
    this.handle = module._PGM_create_handle();
    this.attributeCache = new Map();
  }

  get version() {
    return this.m.UTF8ToString(this.m._PGM_version());
  }

  /** Throw the pending C API error, if any. */
  check() {
    const code = Number(this.m._PGM_error_code(this.handle));
    if (code !== 0) {
      const message = this.m.UTF8ToString(this.m._PGM_error_message(this.handle));
      this.m._PGM_clear_error(this.handle);
      throw new PgmError(code, message);
    }
  }

  /** Call fn with temporary C strings, freed afterwards. */
  withStrings(strings, fn) {
    const pointers = strings.map((s) => this.m.stringToNewUTF8(s));
    try {
      return fn(...pointers);
    } finally {
      pointers.forEach((p) => this.m._free(p));
    }
  }

  metaComponent(dataset, component) {
    const ptr = this.withStrings([dataset, component], (d, c) =>
      this.m._PGM_meta_get_component_by_name(this.handle, d, c),
    );
    this.check();
    return ptr;
  }

  hasComponent(dataset, component) {
    try {
      this.metaComponent(dataset, component);
      return true;
    } catch (e) {
      if (e instanceof PgmError) return false;
      throw e;
    }
  }

  /** All attributes of a component as { name: { ptr, ctype } }. */
  attributes(dataset, component) {
    const key = `${dataset}/${component}`;
    if (!this.attributeCache.has(key)) {
      const m = this.m;
      const comp = this.metaComponent(dataset, component);
      const n = Number(m._PGM_meta_n_attributes(this.handle, comp));
      const result = {};
      for (let i = 0; i < n; ++i) {
        const ptr = m._PGM_meta_get_attribute_by_idx(this.handle, comp, BigInt(i));
        const name = m.UTF8ToString(m._PGM_meta_attribute_name(this.handle, ptr));
        result[name] = { ptr, ctype: Number(m._PGM_meta_attribute_ctype(this.handle, ptr)) };
      }
      this.check();
      this.attributeCache.set(key, result);
    }
    return this.attributeCache.get(key);
  }

  /** Allocate a C API buffer for `rows` (array of objects); unspecified values are NaN/null. */
  createBuffer(dataset, component, rows) {
    const m = this.m;
    const n = rows.length;
    const comp = this.metaComponent(dataset, component);
    const buffer = m._PGM_create_buffer(this.handle, comp, BigInt(n));
    this.check();
    try {
      m._PGM_buffer_set_nan(this.handle, comp, buffer, 0n, BigInt(n));
      this.check();
      const attributes = this.attributes(dataset, component);
      const names = new Set(rows.flatMap((row) => Object.keys(row)));
      for (const name of names) {
        const attribute = attributes[name];
        if (attribute === undefined) {
          throw new PgmError(-1, `Unknown attribute ${dataset}.${component}.${name}`);
        }
        this.withScratch(n * CTypeSize[attribute.ctype], (scratch) => {
          writeValues(m, attribute.ctype, scratch, rows.map((row) => row[name]));
          m._PGM_buffer_set_value(this.handle, attribute.ptr, buffer, scratch, 0n, BigInt(n), -1n);
          this.check();
        });
      }
      return buffer;
    } catch (e) {
      m._PGM_destroy_buffer(buffer);
      throw e;
    }
  }

  /** Read `names` (default: all attributes) from a C API buffer of n rows. */
  readBuffer(dataset, component, buffer, n, names = null) {
    const m = this.m;
    const attributes = this.attributes(dataset, component);
    const rows = Array.from({ length: n }, () => ({}));
    for (const name of names ?? Object.keys(attributes)) {
      const attribute = attributes[name];
      if (attribute === undefined) {
        throw new PgmError(-1, `Unknown attribute ${dataset}.${component}.${name}`);
      }
      this.withScratch(n * CTypeSize[attribute.ctype], (scratch) => {
        m._PGM_buffer_get_value(this.handle, attribute.ptr, buffer, scratch, 0n, BigInt(n), -1n);
        this.check();
        readValues(m, attribute.ctype, scratch, n).forEach((value, i) => {
          rows[i][name] = value;
        });
      });
    }
    return rows;
  }

  withScratch(size, fn) {
    const ptr = this.m._malloc(Math.max(size, 8));
    try {
      return fn(ptr);
    } finally {
      this.m._free(ptr);
    }
  }

  /** Build a (non-batch) const dataset from plain objects and pass it to fn. */
  withConstDataset(dataset, data, fn) {
    const m = this.m;
    const ds = this.withStrings([dataset], (d) => m._PGM_create_dataset_const(this.handle, d, 0n, 1n));
    this.check();
    const buffers = [];
    try {
      for (const [component, rows] of Object.entries(data)) {
        const buffer = this.createBuffer(dataset, component, rows);
        buffers.push(buffer);
        const n = BigInt(rows.length);
        this.withStrings([component], (c) =>
          m._PGM_dataset_const_add_buffer(this.handle, ds, c, n, n, NULL, buffer),
        );
        this.check();
      }
      return fn(ds);
    } finally {
      m._PGM_destroy_dataset_const(ds);
      buffers.forEach((b) => m._PGM_destroy_buffer(b));
    }
  }

  /** Create a model from plain objects: { node: [{ id, u_rated }, ...], line: [...], ... }. */
  createModel(inputData, { systemFrequency = 50.0 } = {}) {
    const counts = Object.fromEntries(Object.entries(inputData).map(([c, rows]) => [c, rows.length]));
    const ptr = this.withConstDataset("input", inputData, (ds) => {
      const model = this.m._PGM_create_model(this.handle, systemFrequency, ds);
      this.check();
      return model;
    });
    return new Model(this, ptr, counts);
  }

  /** Create a model from a serialized power-grid-model JSON input dataset. */
  createModelFromJson(json, { systemFrequency = 50.0 } = {}) {
    const m = this.m;
    const h = this.handle;
    const text = typeof json === "string" ? json : JSON.stringify(json);
    const textPtr = m.stringToNewUTF8(text);
    const namePointers = [];
    const buffers = [];
    let deserializer = NULL;
    let constDataset = NULL;
    try {
      deserializer = m._PGM_create_deserializer_from_null_terminated_string(h, textPtr, BigInt(SerializationFormat.json));
      this.check();
      const writable = m._PGM_deserializer_get_dataset(h, deserializer);
      const info = m._PGM_dataset_writable_get_info(h, writable);
      this.check();
      const dataset = m.UTF8ToString(m._PGM_dataset_info_name(h, info));
      if (dataset !== "input" || Number(m._PGM_dataset_info_is_batch(h, info)) !== 0) {
        throw new PgmError(-1, `Expected a single (non-batch) input dataset, got ${dataset}`);
      }
      const counts = {};
      const nComponents = Number(m._PGM_dataset_info_n_components(h, info));
      for (let i = 0; i < nComponents; ++i) {
        const component = m.UTF8ToString(m._PGM_dataset_info_component_name(h, info, BigInt(i)));
        const total = Number(m._PGM_dataset_info_total_elements(h, info, BigInt(i)));
        counts[component] = total;
        const buffer = m._PGM_create_buffer(h, this.metaComponent(dataset, component), BigInt(total));
        this.check();
        buffers.push(buffer);
        const namePtr = m.stringToNewUTF8(component);
        namePointers.push(namePtr);
        m._PGM_dataset_writable_set_buffer(h, writable, namePtr, NULL, buffer);
        this.check();
      }
      m._PGM_deserializer_parse_to_buffer(h, deserializer);
      this.check();
      constDataset = m._PGM_create_dataset_const_from_writable(h, writable);
      this.check();
      const model = m._PGM_create_model(h, systemFrequency, constDataset);
      this.check();
      return new Model(this, model, counts);
    } finally {
      if (constDataset !== NULL) m._PGM_destroy_dataset_const(constDataset);
      if (deserializer !== NULL) m._PGM_destroy_deserializer(deserializer);
      buffers.forEach((b) => m._PGM_destroy_buffer(b));
      namePointers.forEach((p) => m._free(p));
      m._free(textPtr);
    }
  }
}

export class Model {
  constructor(lib, ptr, counts) {
    this.lib = lib;
    this.ptr = ptr;
    this.counts = counts; // number of elements per component, needed to size output buffers
  }

  /** Apply a (non-batch) update: { sym_load: [{ id: 7, p_specified: 1e6 }], ... }. */
  update(updateData) {
    const lib = this.lib;
    lib.withConstDataset("update", updateData, (ds) => {
      lib.m._PGM_update_model(lib.handle, this.ptr, ds);
      lib.check();
    });
  }

  /**
   * Run a calculation and return the results as { component: [ { attribute: value } ] }.
   * `output` optionally restricts the result: { node: ["id", "u_pu"], line: ["loading"] }.
   */
  calculate({
    calculationType = "power_flow",
    calculationMethod = "newton_raphson",
    symmetric = true,
    errorTolerance = 1e-8,
    maxIterations = 20,
    output = null,
  } = {}) {
    const lib = this.lib;
    const m = lib.m;
    const h = lib.handle;
    const prefix = calculationType === "short_circuit" ? "" : symmetric ? "sym_" : "asym_";
    const dataset = prefix + OutputDataset[calculationType];
    const components = Object.keys(output ?? this.counts).filter(
      (c) => this.counts[c] > 0 && lib.hasComponent(dataset, c),
    );

    const buffers = {};
    const ds = lib.withStrings([dataset], (d) => m._PGM_create_dataset_mutable(h, d, 0n, 1n));
    lib.check();
    const options = m._PGM_create_options(h);
    lib.check();
    try {
      for (const component of components) {
        const n = BigInt(this.counts[component]);
        buffers[component] = m._PGM_create_buffer(h, lib.metaComponent(dataset, component), n);
        lib.check();
        lib.withStrings([component], (c) =>
          m._PGM_dataset_mutable_add_buffer(h, ds, c, n, n, NULL, buffers[component]),
        );
        lib.check();
      }
      m._PGM_set_calculation_type(h, options, BigInt(CalculationType[calculationType]));
      m._PGM_set_calculation_method(h, options, BigInt(CalculationMethod[calculationMethod]));
      m._PGM_set_symmetric(h, options, symmetric ? 1n : 0n);
      m._PGM_set_err_tol(h, options, errorTolerance);
      m._PGM_set_max_iter(h, options, BigInt(maxIterations));
      m._PGM_set_threading(h, options, -1n); // single-threaded WebAssembly build
      lib.check();

      m._PGM_calculate(h, this.ptr, options, ds, NULL);
      lib.check();

      return Object.fromEntries(
        components.map((c) => [
          c,
          lib.readBuffer(dataset, c, buffers[c], this.counts[c], output?.[c] ?? null),
        ]),
      );
    } finally {
      m._PGM_destroy_options(options);
      m._PGM_destroy_dataset_mutable(ds);
      Object.values(buffers).forEach((b) => m._PGM_destroy_buffer(b));
    }
  }

  destroy() {
    if (this.ptr !== NULL) {
      this.lib.m._PGM_destroy_model(this.ptr);
      this.ptr = NULL;
    }
  }
}

// --- typed memory access (null values follow the power-grid-model conventions) ---

const NA_INT32 = -2147483648;
const NA_INT8 = -128;

function writeValues(m, ctype, ptr, values) {
  switch (ctype) {
    case CType.int32: {
      const view = new Int32Array(m.HEAPU8.buffer, ptr, values.length);
      values.forEach((v, i) => (view[i] = v ?? NA_INT32));
      break;
    }
    case CType.int8: {
      const view = new Int8Array(m.HEAPU8.buffer, ptr, values.length);
      values.forEach((v, i) => (view[i] = v ?? NA_INT8));
      break;
    }
    case CType.double: {
      const view = new Float64Array(m.HEAPU8.buffer, ptr, values.length);
      values.forEach((v, i) => (view[i] = v ?? NaN));
      break;
    }
    case CType.double3: {
      const view = new Float64Array(m.HEAPU8.buffer, ptr, values.length * 3);
      values.forEach((v, i) => {
        const triple = Array.isArray(v) ? v : [v, v, v];
        for (let k = 0; k < 3; ++k) view[3 * i + k] = triple[k] ?? NaN;
      });
      break;
    }
    default:
      throw new PgmError(-1, `Unsupported ctype ${ctype}`);
  }
}

function readValues(m, ctype, ptr, n) {
  switch (ctype) {
    case CType.int32:
      return Array.from(new Int32Array(m.HEAPU8.buffer, ptr, n), (v) => (v === NA_INT32 ? null : v));
    case CType.int8:
      return Array.from(new Int8Array(m.HEAPU8.buffer, ptr, n), (v) => (v === NA_INT8 ? null : v));
    case CType.double:
      return Array.from(new Float64Array(m.HEAPU8.buffer, ptr, n));
    case CType.double3: {
      const view = new Float64Array(m.HEAPU8.buffer, ptr, n * 3);
      return Array.from({ length: n }, (_, i) => [view[3 * i], view[3 * i + 1], view[3 * i + 2]]);
    }
    default:
      throw new PgmError(-1, `Unsupported ctype ${ctype}`);
  }
}
