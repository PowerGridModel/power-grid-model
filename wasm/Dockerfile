# syntax=docker/dockerfile:1
# SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
#
# SPDX-License-Identifier: MPL-2.0

# WebAssembly build of the power-grid-model C API.
#
# Build from the repository root; the result (module + demo page) lands in wasm/dist:
#
#   docker build -f wasm/Dockerfile --output wasm/dist .
#
# The build stage also runs the Node smoke test (wasm/test/smoke_test.mjs) against
# the power flow validation cases, so a successful build is a tested build.

ARG EMSDK_VERSION=7.0.5

# ---------------------------------------------------------------------------
# toolchain: Emscripten + CMake >= 4.3 + the header-only C++ dependencies
# ---------------------------------------------------------------------------
FROM emscripten/emsdk:${EMSDK_VERSION} AS toolchain

ENV UV_INSTALL_DIR=/usr/local/bin UV_LINK_MODE=copy
RUN curl -LsSf https://astral.sh/uv/install.sh | sh

RUN UV_TOOL_DIR=/opt/pgm-tools/tools \
    UV_TOOL_BIN_DIR=/opt/pgm-tools/bin \
    sh -c "uv tool install 'cmake>=4.3' && uv tool install ninja && uv tool install pgm-build-deps"
ENV PATH="/opt/pgm-tools/bin:${PATH}"

# Same dependency provisioner as Linux CI and the C++ devcontainer; resolve the
# CMake prefixes once so they are part of the cached image layer.
RUN pgm-build-setup-local-prefix > /opt/pgm-tools/cmake-prefixes \
    && test -s /opt/pgm-tools/cmake-prefixes

# ---------------------------------------------------------------------------
# build: compile, install to /dist and smoke-test in Node
# ---------------------------------------------------------------------------
FROM toolchain AS build

WORKDIR /src
COPY VERSION ./
COPY power_grid_model_c ./power_grid_model_c
COPY wasm/CMakeLists.txt ./wasm/

RUN CMAKE_PREFIX_PATH="$(cat /opt/pgm-tools/cmake-prefixes)" \
        emcmake cmake -S wasm -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    && cmake --build /build \
    && cmake --install /build --prefix /dist

# JS wrapper + demo page; copied after the compile step so editing them does not recompile
COPY wasm/web /dist/

COPY tests/data/power_flow ./tests/data/power_flow
COPY wasm/test ./wasm/test
RUN node wasm/test/smoke_test.mjs /dist tests/data/power_flow

# ---------------------------------------------------------------------------
# dist: only the artifacts, for `docker build --output`
# ---------------------------------------------------------------------------
FROM scratch AS dist
COPY --from=build /dist /
