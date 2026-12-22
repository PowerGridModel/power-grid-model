# SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
#
# SPDX-License-Identifier: MPL-2.0

# WebAssembly build of the power-grid-model C API.
#
# Standalone project (configure with `emcmake cmake -S wasm ...`): it reuses the
# core header-only library and the C API sources, but links them into a single
# Emscripten ES module (power_grid_model.mjs + power_grid_model.wasm) instead of
# a shared library. Single-threaded, browser + Node.

cmake_minimum_required(VERSION 4.3)

get_filename_component(PGM_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(PGM_C_DIR "${PGM_ROOT}/power_grid_model_c/power_grid_model_c")

# same version parsing as cmake/pgm_version.cmake, but relative to the repository root
file(READ "${PGM_ROOT}/VERSION" _PGM_VERSION)
string(STRIP ${_PGM_VERSION} _PGM_VERSION_STRIPPED)
string(
    REGEX REPLACE "^([0-9]+\\.[0-9]+(\\.[0-9]+)?).*"
    "\\1"
    PGM_VERSION
    "${_PGM_VERSION_STRIPPED}"
)

project(power_grid_model_wasm VERSION ${PGM_VERSION} LANGUAGES C CXX)

if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "The WebAssembly build must be configured with emcmake.")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# The Emscripten toolchain only searches its own sysroot. The dependencies are
# header-only, so it is safe to also take them from the host prefixes.
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE BOTH)

# libboost-headers packaged by conda does not come with BoostConfig.cmake
cmake_policy(SET CMP0167 OLD)
find_package(Boost REQUIRED)
find_package(Eigen3 CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(msgpack-cxx REQUIRED)

# core header-only library (target: power_grid_model)
add_subdirectory(
    "${PGM_ROOT}/power_grid_model_c/power_grid_model"
    power_grid_model
)

# Collect every C API function from the public headers, so the export list stays
# in sync with the API. (Exported data symbols such as PGM_def_* are not functions
# and are not exported: use the PGM_meta_* functions instead.)
file(GLOB pgm_c_public_headers "${PGM_C_DIR}/include/power_grid_model_c/*.h")
set(pgm_wasm_exports "_malloc" "_free")
foreach(header IN LISTS pgm_c_public_headers)
    file(READ "${header}" header_content)
    string(
        REGEX MATCHALL "PGM_API[A-Za-z0-9_ \t\r\n*]+PGM_[a-z][A-Za-z0-9_]*\\("
        declarations
        "${header_content}"
    )
    foreach(declaration IN LISTS declarations)
        string(
            REGEX REPLACE ".*[ \t\r\n*](PGM_[a-z][A-Za-z0-9_]*)\\($"
            "_\\1"
            function_name
            "${declaration}"
        )
        list(APPEND pgm_wasm_exports "${function_name}")
    endforeach()
endforeach()
list(REMOVE_DUPLICATES pgm_wasm_exports)
list(LENGTH pgm_wasm_exports pgm_wasm_n_exports)
message(STATUS "Exporting ${pgm_wasm_n_exports} functions from the WebAssembly module")
list(JOIN pgm_wasm_exports "," pgm_wasm_exports_joined)

file(GLOB pgm_c_sources "${PGM_C_DIR}/src/*.cpp")

add_executable(power_grid_model_wasm ${pgm_c_sources})
set_target_properties(
    power_grid_model_wasm
    PROPERTIES OUTPUT_NAME power_grid_model SUFFIX ".mjs"
)
target_include_directories(
    power_grid_model_wasm
    PRIVATE "${PGM_C_DIR}/include" "${PGM_C_DIR}/src"
)
target_link_libraries(power_grid_model_wasm PRIVATE power_grid_model)
target_compile_definitions(
    power_grid_model_wasm
    PRIVATE PGM_VERSION="${PGM_VERSION}"
)

# The C API converts C++ exceptions to error codes, so exception catching must be
# enabled; native WebAssembly exception handling is the fast option.
target_compile_options(power_grid_model_wasm PRIVATE -fwasm-exceptions)
target_link_options(
    power_grid_model_wasm
    PRIVATE
        -fwasm-exceptions
        "-sEXPORTED_FUNCTIONS=${pgm_wasm_exports_joined}"
        "-sEXPORTED_RUNTIME_METHODS=UTF8ToString,stringToNewUTF8,HEAPU8,HEAP32,HEAPF64,HEAP64"
        -sMODULARIZE=1
        -sEXPORT_ES6=1
        -sEXPORT_NAME=createPowerGridModelModule
        -sENVIRONMENT=web,worker,node
        -sALLOW_MEMORY_GROWTH=1
        -sSTACK_SIZE=1MB
)

install(
    FILES
        "$<TARGET_FILE:power_grid_model_wasm>"
        "$<TARGET_FILE_DIR:power_grid_model_wasm>/power_grid_model.wasm"
    DESTINATION .
)
