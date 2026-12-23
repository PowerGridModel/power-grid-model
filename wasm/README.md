<!--
SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>

SPDX-License-Identifier: MPL-2.0
-->

# power-grid-model C API as WebAssembly

Single-threaded Emscripten build of the C API for the browser (Node works too), plus a
thin JavaScript wrapper and a demo page.

## Build

From the repository root (only Docker is needed):

```sh
docker build -f wasm/Dockerfile --output wasm/dist .
```

The build also runs [`test/smoke_test.mjs`](test/smoke_test.mjs) in Node. It checks the
symmetric power flow validation cases in `tests/data/power_flow` against their reference
output, checks that errors arrive as `PgmError`, and runs the demo grid.

## Run the demo

The page loads ES modules and a `.wasm` file, so it must be served over HTTP:

```sh
python -m http.server 8000 -d wasm/dist
```

Open <http://localhost:8000>. `?p=7` sets the initial load in MW.

The demo is a 10 kV ring (N2–N5) fed from a substation, with a long spur to N6. The
slider sets the load at N6 from −8 to +8 MW. Negative values are generation, and the
arrowhead flips towards the bus. Reactive power follows Q = 0.2·P (`grid.mjs`). Bus
colors: blue = low, green = 1.0 pu, red = high (0.90–1.10 pu). Line colors: green → red
for 0–120 % loading. Each slider change calls `model.update()` and then a
Newton-Raphson `model.calculate()`.

### Single-file version

To share the demo without a server, bundle it into one HTML file after the build:

```sh
python wasm/bundle.py
```

This writes `wasm/dist/power-grid-model-demo.html`, which opens straight from the file
system. The script inlines the ES modules and embeds the `.wasm` file as base64 (about a
third larger), passed in through Emscripten's `instantiateWasm` option. It rewrites the
sources as text, so it stops with an error if an `import` line it expects in
`web/*.mjs` has changed.

## Contents

| file | purpose |
| --- | --- |
| `CMakeLists.txt` | standalone Emscripten project: C API sources -> `power_grid_model.mjs` + `.wasm` |
| `Dockerfile` | Emscripten + CMake + header-only dependencies (via `pgm-build-deps`), build, test |
| `web/pgm.mjs` | JS wrapper: datasets as plain objects, buffers through the C API meta data |
| `web/grid.mjs`, `web/demo.mjs`, `web/index.html` | demo: tiny 10 kV grid, slider, voltage/loading colors |
| `bundle.py` | bundles `dist/` into a single self-contained `power-grid-model-demo.html` |
| `test/smoke_test.mjs` | Node smoke test run by the Docker build |

## Using the wrapper

```js
import { loadPowerGridModel } from "./pgm.mjs";

const pgm = await loadPowerGridModel();
const model = pgm.createModel({ node: [...], line: [...], source: [...], sym_load: [...] });
model.update({ sym_load: [{ id: 7, p_specified: 1e6 }] });
const result = model.calculate({ output: { node: ["id", "u_pu"], line: ["id", "loading"] } });
```

`pgm.createModelFromJson(text)` accepts the power-grid-model JSON serialization format.

## Design notes and pitfalls

Tool versions: Emscripten 7.0.5 (`EMSDK_VERSION` build argument), CMake ≥ 4.3 from uv
(4.5.1 at the time of writing), Node 24 (bundled with emsdk). The emsdk image's own
CMake 3.28 is too old.

- **Separate CMake project.** The top-level project builds the C API as a `SHARED`
  library. Emscripten does not support shared libraries, and CMake ≥ 4 then fails
  (policy CMP0164). The top level also requires CLI11. `wasm/CMakeLists.txt` therefore
  pulls in only the core `power_grid_model` interface target and compiles
  `power_grid_model_c/src/*.cpp` into one `add_executable` that outputs `.mjs` + `.wasm`.
  It parses `VERSION` itself, because `cmake/pgm_version.cmake` reads it relative to
  `CMAKE_CURRENT_SOURCE_DIR`.
- **Finding the dependencies.** The Emscripten toolchain only searches its sysroot, so
  `CMAKE_FIND_ROOT_PATH_MODE_PACKAGE/INCLUDE` are set to `BOTH`. That is safe because all
  dependencies are header-only. `pgm-build-setup-local-prefix` outputs a `:`-separated
  list, so it must go into the `CMAKE_PREFIX_PATH` *environment variable*. Passed as
  `-DCMAKE_PREFIX_PATH=` it is not split.
- **Exports.** `EXPORTED_FUNCTIONS` is generated from all `PGM_API` *functions* in
  `include/power_grid_model_c/*.h` with a regex (100 at the time of writing), plus
  `_malloc`/`_free`. The data symbols `PGM_def_*` are not exported; use `PGM_meta_*`
  instead. A wrong name in the list fails at link time.
- **Exceptions.** By default Emscripten aborts instead of catching exceptions, and the C
  API depends on catching them. `-fwasm-exceptions` must be set at compile *and* link
  time.
- **Threads.** The build has no pthreads, so a `std::jthread` cannot start. The only
  change to the core is in `job_dispatch.hpp`: `n_threads()` returns 1 when
  `__EMSCRIPTEN__` is defined and `__EMSCRIPTEN_PTHREADS__` is not. The wrapper also
  sets threading to −1. Adding pthreads would need `-pthread`, and COOP/COEP headers
  in the browser.
- **Other link flags.** `MODULARIZE` + `EXPORT_ES6` (factory `createPowerGridModelModule`),
  `ENVIRONMENT=web,worker,node`, `ALLOW_MEMORY_GROWTH`, `STACK_SIZE=1MB` (the default is
  64 KB).
- **Wrapper.** `PGM_Idx` is `int64_t` and crosses the boundary as `BigInt` (pass `0n`,
  `BigInt(n)`). Pointers and `size_t` are numbers. Memory is limited to 4 GB (wasm32).
  The wrapper never hardcodes struct layouts: it uses `PGM_create_buffer`,
  `PGM_buffer_set_nan`, `PGM_buffer_set_value` and `PGM_buffer_get_value` with
  stride −1. It reads `HEAPU8.buffer` again after every `malloc`, because memory growth
  replaces it. The model does not report its component counts, so the wrapper stores
  them from the input to size the output buffers. Null values: NaN,
  int32 −2³¹, int8 −128.
- **Docker layers.** Only `wasm/CMakeLists.txt` is copied before compiling. `wasm/web`,
  `wasm/test` and the test data come after the compile step, so editing them rebuilds in
  about 5 s instead of about 2 min. `Dockerfile.dockerignore` limits the build context to
  the files listed in the Dockerfile.
- **Smoke test comparison.** It follows `tests/unit/utils.py::compare_result`:
  `u_angle` is shifted relative to the first entry, and `*_angle` values are compared as
  phasors together with their magnitude. Comparing angles directly fails on 2π wraps
  (`multi-source-with-angle`) and on global angle shifts (`generic_branch`). Cases whose
  `params.json` has keys other than `calculation_method`, `rtol` and `atol` are skipped.
  Currently 46 runs pass and none are skipped.

## Checking the page in a browser (headless)

On Windows, use Edge headless with a *fresh* `--user-data-dir` on every run. Otherwise
Edge serves the previous `demo.mjs` from its cache. Under `--virtual-time-budget` the
displayed calculation time is always 0.00 ms.

```sh
python -m http.server 8765 --bind 127.0.0.1 -d wasm/dist &
"/c/Program Files (x86)/Microsoft/Edge/Application/msedge.exe" --headless=new --disable-gpu \
  --hide-scrollbars --user-data-dir="$TMP/edge-$RANDOM" --window-size=1100,900 \
  --virtual-time-budget=5000 --screenshot="$TMP/demo.png" "http://127.0.0.1:8765/index.html?p=-8"
```

Python's `http.server` already sends the right MIME types for `.mjs` and `.wasm`.

## Possible next steps

- pthreads build for parallel batch calculations (needs cross-origin isolation)
- `-msimd128` (Eigen WASM SIMD) and a size/performance comparison with native
- batch datasets and msgpack in the JS wrapper; TypeScript types
- run the C API unit tests (doctest) under Node
