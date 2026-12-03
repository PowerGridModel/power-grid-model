// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#define PGM_DLL_EXPORTS

#include "options.hpp"
#include "handle.hpp"
#include "input_sanitization.hpp"
#include "safe_memory_handling.hpp"

#include "power_grid_model_c/basics.h"
#include "power_grid_model_c/options.h"

namespace {
using namespace power_grid_model;

using power_grid_model_c::call_with_catch;
using power_grid_model_c::create;
using power_grid_model_c::destroy;
using power_grid_model_c::safe_ptr_get;
} // namespace

// options
PGM_Options* PGM_create_options(PGM_Handle* handle) noexcept {
    return call_with_catch(handle, [] { return create<PGM_Options>(); });
}
void PGM_destroy_options(PGM_Options* opt) noexcept { destroy(opt); }
void PGM_set_calculation_type(PGM_Handle* handle, PGM_Options* opt, PGM_Idx type) noexcept {
    call_with_catch(handle, [opt, type] { safe_ptr_get(opt).calculation_type = type; });
}
void PGM_set_calculation_method(PGM_Handle* handle, PGM_Options* opt, PGM_Idx method) noexcept {
    call_with_catch(handle, [opt, method] { safe_ptr_get(opt).calculation_method = method; });
}
void PGM_set_symmetric(PGM_Handle* handle, PGM_Options* opt, PGM_Idx sym) noexcept {
    call_with_catch(handle, [opt, sym] { safe_ptr_get(opt).symmetric = sym; });
}
void PGM_set_err_tol(PGM_Handle* handle, PGM_Options* opt, double err_tol) noexcept {
    call_with_catch(handle, [opt, err_tol] { safe_ptr_get(opt).err_tol = err_tol; });
}
void PGM_set_max_iter(PGM_Handle* handle, PGM_Options* opt, PGM_Idx max_iter) noexcept {
    call_with_catch(handle, [opt, max_iter] { safe_ptr_get(opt).max_iter = max_iter; });
}
void PGM_set_threading(PGM_Handle* handle, PGM_Options* opt, PGM_Idx threading) noexcept {
    call_with_catch(handle, [opt, threading] { safe_ptr_get(opt).threading = threading; });
}
void PGM_set_short_circuit_voltage_scaling(PGM_Handle* handle, PGM_Options* opt,
                                           PGM_Idx short_circuit_voltage_scaling) noexcept {
    call_with_catch(handle, [opt, short_circuit_voltage_scaling] {
        safe_ptr_get(opt).short_circuit_voltage_scaling = short_circuit_voltage_scaling;
    });
}
void PGM_set_calculation_initialization(PGM_Handle* handle, PGM_Options* opt,
                                        PGM_Idx calculation_initialization) noexcept {
    call_with_catch(handle, [opt, calculation_initialization] {
        safe_ptr_get(opt).calculation_initialization = calculation_initialization;
    });
}
void PGM_set_batch_initialization(PGM_Handle* handle, PGM_Options* opt, PGM_Idx batch_initialization) noexcept {
    call_with_catch(handle,
                    [opt, batch_initialization] { safe_ptr_get(opt).batch_initialization = batch_initialization; });
}
void PGM_set_tap_changing_strategy(PGM_Handle* handle, PGM_Options* opt, PGM_Idx tap_changing_strategy) noexcept {
    call_with_catch(handle,
                    [opt, tap_changing_strategy] { safe_ptr_get(opt).tap_changing_strategy = tap_changing_strategy; });
}
void PGM_set_experimental_features(PGM_Handle* handle, PGM_Options* opt, PGM_Idx experimental_features) noexcept {
    call_with_catch(handle,
                    [opt, experimental_features] { safe_ptr_get(opt).experimental_features = experimental_features; });
}
