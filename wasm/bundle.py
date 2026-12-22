#!/usr/bin/env python3
# SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
#
# SPDX-License-Identifier: MPL-2.0

"""Bundle the WebAssembly demo in wasm/dist into one self-contained HTML file.

    python wasm/bundle.py

The ES modules are inlined into a single <script type="module">: grid.mjs and pgm.mjs each
become an object in their own scope, the Emscripten module stays at top level, and the .wasm
binary is embedded as base64 and passed in through Emscripten's instantiateWasm hook. The
result opens from the file system, without an HTTP server.
"""

import base64
import re
from pathlib import Path

DIST = Path(__file__).parent / "dist"
OUTPUT = DIST / "power-grid-model-demo.html"

EXPORTED_NAME = re.compile(r"^export (?:async )?(?:const|let|var|function|class) (\w+)", re.MULTILINE)
EXPORT_KEYWORD = re.compile(r"^export ", re.MULTILINE)

WASM_LOADER = """\
const WASM_BASE64 = "@WASM_BASE64@";

function instantiateWasmFromBase64(imports, callback) {
  const binary = Uint8Array.from(atob(WASM_BASE64), (c) => c.charCodeAt(0));
  WebAssembly.instantiate(binary, imports).then((result) => callback(result.instance, result.module));
  return {};
}"""


def replace_once(code: str, old: str, new: str, file: str) -> str:
    """Replace `old` by `new`, failing if `old` does not occur exactly once.

    The bundle rewrites the sources by plain text, so a source change must fail here
    instead of producing a page that breaks in the browser.
    """
    count = code.count(old)
    if count != 1:
        raise SystemExit(f"{file}: expected {old!r} exactly once, found it {count} times")
    return code.replace(old, new)


def as_object(code: str) -> str:
    """Turn an ES module without imports into an expression that evaluates to its exports."""
    names = EXPORTED_NAME.findall(code)
    body = EXPORT_KEYWORD.sub("", code)
    return f"(() => {{\n{body}\nreturn {{ {', '.join(names)} }};\n}})()"


def main() -> None:
    def read(name: str) -> str:
        path = DIST / name
        if not path.is_file():
            raise SystemExit(f"{path} not found: build first (see wasm/README.md)")
        return path.read_text(encoding="utf-8")

    html = read("index.html")
    emscripten = read("power_grid_model.mjs")
    grid = read("grid.mjs")
    pgm = read("pgm.mjs")
    demo = read("demo.mjs")
    wasm = (DIST / "power_grid_model.wasm").read_bytes()

    # The Emscripten module stays at top level: it may use top-level await
    emscripten = replace_once(emscripten, "export default createPowerGridModelModule;", "", "power_grid_model.mjs")
    # ... and pgm.mjs uses it from there
    pgm = replace_once(pgm, 'import createPowerGridModelModule from "./power_grid_model.mjs";', "", "pgm.mjs")

    demo = replace_once(demo, 'import * as grid from "./grid.mjs";', f"const grid = {as_object(grid)};", "demo.mjs")
    demo = replace_once(
        demo,
        'import { loadPowerGridModel } from "./pgm.mjs";',
        f"const {{ loadPowerGridModel }} = {as_object(pgm)};",
        "demo.mjs",
    )
    demo = replace_once(
        demo,
        "await loadPowerGridModel()",
        "await loadPowerGridModel({ instantiateWasm: instantiateWasmFromBase64 })",
        "demo.mjs",
    )

    wasm_loader = WASM_LOADER.replace("@WASM_BASE64@", base64.b64encode(wasm).decode("ascii"))
    script = f"// Bundled from wasm/dist by wasm/bundle.py: do not edit.\n\n{emscripten}\n\n{wasm_loader}\n\n{demo}"
    html = replace_once(
        html,
        '<script type="module" src="./demo.mjs"></script>',
        f'<script type="module">\n{script}\n</script>',
        "index.html",
    )

    OUTPUT.write_text(html, encoding="utf-8")
    print(f"Wrote {OUTPUT} ({OUTPUT.stat().st_size:,} bytes)")


if __name__ == "__main__":
    main()
