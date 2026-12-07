// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#define PGM_DLL_EXPORTS

#include "forward_declarations.hpp"
#include "handle.hpp"
#include "input_sanitization.hpp"
#include "logger.hpp"
#include "logger_fwd.hpp"
#include "math_solver.hpp"

#include "options_utils.hpp" // NOLINT(misc-include-cleaner)
#include "safe_memory_handling.hpp"

#include "power_grid_model_c/basics.h"
#include "power_grid_model_c/error_codes.h"
#include "power_grid_model_c/model.h"

#include <power_grid_model/auxiliary/dataset.hpp>
#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/enum.hpp>
#include <power_grid_model/common/error_codes.hpp>
#include <power_grid_model/common/exception.hpp>
#include <power_grid_model/common/logging.hpp>
#include <power_grid_model/common/timer.hpp>
#include <power_grid_model/main_model.hpp>
#include <power_grid_model/main_model_fwd.hpp>

#include <algorithm>
#include <array>
#include <cassert>
#include <concepts>
#include <exception>
#include <format>
#include <memory>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace power_grid_model;

using power_grid_model_c::call_with_catch;
using power_grid_model_c::cast_to_c;
using power_grid_model_c::cast_to_cpp;
using power_grid_model_c::create;
using power_grid_model_c::destroy;
using power_grid_model_c::get_calculation_initialization;
using power_grid_model_c::get_calculation_method;
using power_grid_model_c::get_calculation_symmetry;
using power_grid_model_c::get_calculation_type;
using power_grid_model_c::get_logger;
using power_grid_model_c::get_math_solver_dispatcher;
using power_grid_model_c::get_optimizer_strategy;
using power_grid_model_c::get_optimizer_type;
using power_grid_model_c::get_short_circuit_voltage_scaling;
using power_grid_model_c::safe_ptr;
using power_grid_model_c::safe_ptr_get;
using power_grid_model_c::safe_ptr_maybe_nullptr;
using power_grid_model_c::safe_str_view;
using power_grid_model_c::ScopedModuleLogger;
using power_grid_model_c::to_c_enum;
using power_grid_model_c::unsafe_enum;
} // namespace

// create model
PGM_PowerGridModel* PGM_create_model(PGM_Handle* handle, double system_frequency,
                                     PGM_ConstDataset const* input_dataset) noexcept {
    return call_with_catch(handle, [system_frequency, input_dataset, handle] {
        auto& logger = get_logger(safe_ptr_get(handle).logger);
        Timer const total_timer{logger, LogEvent::total};
        Timer const initialization_timer{logger, LogEvent::build_model};
        auto model = std::unique_ptr<MainModel>{create<MainModel>(
            system_frequency, safe_ptr_get(cast_to_cpp(input_dataset)), get_math_solver_dispatcher(), 0, logger)};
        model->reset_logger();
        return cast_to_c(model.release());
    });
}

// update model
void PGM_update_model(PGM_Handle* handle, PGM_PowerGridModel* model, PGM_ConstDataset const* update_dataset) noexcept {
    call_with_catch(handle, [handle, model, update_dataset] {
        auto& cpp_model = safe_ptr_get(cast_to_cpp(model));
        ScopedModuleLogger const logger_guard{cpp_model, get_logger(safe_ptr_get(handle).logger)};
        cpp_model.update_components<permanent_update_t>(safe_ptr_get(cast_to_cpp(update_dataset)));
    });
}

// copy model
PGM_PowerGridModel* PGM_copy_model(PGM_Handle* handle, PGM_PowerGridModel const* model) noexcept {
    return call_with_catch(handle, [model, handle] {
        auto& logger = get_logger(safe_ptr_get(handle).logger);
        auto copied_model = std::unique_ptr<MainModel>{create<MainModel>(safe_ptr_get(cast_to_cpp(model)), logger)};
        copied_model->reset_logger();
        return cast_to_c(copied_model.release());
    });
}

// get indexer
void PGM_get_indexer(PGM_Handle* handle, PGM_PowerGridModel const* model, char const* component, PGM_Idx size,
                     PGM_ID const* ids, PGM_Idx* indexer) noexcept {
    call_with_catch(handle, [model, component, size, ids, indexer] {
        safe_ptr_get(cast_to_cpp(model)).get_indexer(safe_str_view(component), safe_ptr(ids), size, safe_ptr(indexer));
    });
}

// helper functions
namespace {
void check_no_experimental_features_used(MainModel const& model, MainModel::Options const& opt,
                                         ConstDataset const* batch_dataset) {
    // optionally add experimental feature checks here
    using namespace std::string_literals;

    model.check_no_experimental_features_used(opt, batch_dataset);
}

// output of these components is not produced by the respective calculation type; mirrors the Python implementation
std::span<std::string_view const> excluded_output_components(CalculationType calculation_type) {
    using namespace std::string_view_literals;

    static constexpr std::array power_flow{"sym_voltage_sensor"sv,
                                           "asym_voltage_sensor"sv,
                                           "sym_power_sensor"sv,
                                           "asym_power_sensor"sv,
                                           "sym_current_sensor"sv,
                                           "asym_current_sensor"sv,
                                           "fault"sv};
    static constexpr std::array state_estimation{"fault"sv, "transformer_tap_regulator"sv, "voltage_regulator"sv};
    static constexpr std::array short_circuit{
        "sym_voltage_sensor"sv, "asym_voltage_sensor"sv, "sym_power_sensor"sv,          "asym_power_sensor"sv,
        "sym_current_sensor"sv, "asym_current_sensor"sv, "transformer_tap_regulator"sv, "voltage_regulator"sv};
    switch (calculation_type) {
    case CalculationType::power_flow:
        return power_flow;
    case CalculationType::state_estimation:
        return state_estimation;
    case CalculationType::short_circuit:
        return short_circuit;
    default:
        return {};
    }
}

void check_no_future_deprecations(MainModel const& model, MainModel::Options const& opt,
                                  ConstDataset const* batch_dataset, MutableDataset const& output_dataset) {
    // TODO(mgovers): v2: always run this check
    for (auto const component : excluded_output_components(opt.calculation_type)) {
        if (output_dataset.contains_component(component)) {
            throw DatasetError{
                std::format("Requesting {} output for this calculation type is deprecated and will raise an error in "
                            "power-grid-model v2\n",
                            component)};
        }
    }

    model.check_no_future_deprecations(opt, batch_dataset);
}

void check_experimental_support(Idx experimental_features, MainModel const& model, MainModel::Options const& opt,
                                ConstDataset const* batch_dataset, MutableDataset const& output_dataset) {
    switch (experimental_features) {
    case PGM_experimental_features_disabled:
        check_no_experimental_features_used(model, opt, batch_dataset);
        break;
    case PGM_experimental_features_enabled:
        check_no_future_deprecations(model, opt, batch_dataset, output_dataset);
        break;
    default:
        throw BadRequestEnumValueError{"calculate_impl", "PGM_ExperimentalFeatures", experimental_features};
    }
}

void check_calculate_valid_options(PGM_Options const& opt) {
    if (opt.tap_changing_strategy != PGM_tap_changing_strategy_disabled && opt.calculation_type != PGM_power_flow) {
        // illegal combination of options
        throw InvalidArguments{"PGM_calculate",
                               InvalidArguments::TypeValuePair{.name = "PGM_TapChangingStrategy",
                                                               .value = std::to_string(opt.tap_changing_strategy)}};
    }
}

constexpr auto extract_calculation_options(PGM_Options const& opt) {
    return MainModel::Options{.calculation_type = get_calculation_type(opt),
                              .calculation_symmetry = get_calculation_symmetry(opt),
                              .calculation_method = get_calculation_method(opt),
                              .optimizer_type = get_optimizer_type(opt),
                              .optimizer_strategy = get_optimizer_strategy(opt),
                              .err_tol = opt.err_tol,
                              .max_iter = opt.max_iter,
                              .threading = opt.threading,
                              .short_circuit_voltage_scaling = get_short_circuit_voltage_scaling(opt),
                              .calculation_initialization = get_calculation_initialization(opt)};
}

void calculate_single_batch_dimension_impl(MainModel& model, MainModel::Options const& options,
                                           MutableDataset const& output_dataset, ConstDataset const* batch_dataset) {
    // check dataset integrity
    if ((batch_dataset != nullptr) && (!batch_dataset->is_batch() || !output_dataset.is_batch())) {
        throw BadRequest{"If batch_dataset is provided. Both batch_dataset and output_dataset should be a batch!\n"};
    }

    ConstDataset const& exported_update_dataset = batch_dataset != nullptr
                                                      ? safe_ptr_get(batch_dataset)
                                                      : ConstDataset{false, 1, "update", output_dataset.meta_data()};

    model.calculate(options, output_dataset, exported_update_dataset);
}

struct BatchExceptionHandler : public power_grid_model_c::DefaultExceptionHandler {
    void operator()(PGM_Handle& handle) const { // NOLINT(bugprone-derived-method-shadowing-base-method)
        std::exception_ptr const ex_ptr = std::current_exception();
        assert(ex_ptr != nullptr);
        try {
            std::rethrow_exception(ex_ptr);
        } catch (BatchCalculationError const& ex) {
            handle_regular_error(handle, ex, PGM_batch_error);
            handle.failed_scenarios = ex.failed_scenarios();
            handle.batch_error_codes = ex.err_codes() |
                                       std::views::transform([](PowerGridErrorCode code) { return to_c_enum(code); }) |
                                       std::ranges::to<IdxVector>();
            handle.batch_errs = ex.err_msgs();
        } catch (PowerGridError const& ex) {
            handle_regular_error(handle, ex, static_cast<PGM_Idx>(std::to_underlying(ex.error_code())));
        } catch (std::exception& ex) { // NOSONAR(S1181)
            handle_regular_error(handle, ex, PGM_regular_error);
        } catch (...) { // NOSONAR(S2738)
            handle_unkown_error(handle);
        }
    }
};

constexpr BatchExceptionHandler batch_exception_handler{};

template <typename T, non_owning_view_c R>
    requires std::convertible_to<std::ranges::range_value_t<R>, T>
void append_range(std::vector<T>& vec, R range) {
    std::ranges::move(range, std::back_inserter(vec));
}

class MDBatchExceptionHandler : public power_grid_model_c::DefaultExceptionHandler {
  public:
    MDBatchExceptionHandler(Idx scenario_offset, Idx stride_size)
        : scenario_offset_{scenario_offset}, stride_size_{stride_size} {
        assert(scenario_offset_ >= 0);
        assert(stride_size_ > 0);
    }

    void operator()(PGM_Handle& handle) const noexcept { // NOLINT(bugprone-derived-method-shadowing-base-method)
        using namespace std::string_literals;

        std::exception_ptr const ex_ptr = std::current_exception();
        assert(ex_ptr != nullptr);
        try {
            std::rethrow_exception(ex_ptr);
        } catch (BatchCalculationError const& ex) {
            handle_regular_error(handle, ex, PGM_batch_error);
            append_range(handle.failed_scenarios,
                         ex.failed_scenarios() | std::views::transform([scenario_offset = scenario_offset_](Idx idx) {
                             return idx + scenario_offset;
                         }));

            append_range(handle.batch_error_codes, ex.err_codes() | std::views::transform([](PowerGridErrorCode code) {
                                                       return to_c_enum(code);
                                                   }));
            append_range(handle.batch_errs, by_ref(ex.err_msgs()));
        } catch (PowerGridError const& ex) {
            append_stride_failure(handle, ex, static_cast<Idx>(std::to_underlying(ex.error_code())));
        } catch (std::exception const& ex) {
            append_stride_failure(handle, ex, PGM_regular_error);
        } catch (...) { // NOSONAR(S2738)
            handle_unkown_error(handle);
        }
    }

  private:
    // the whole stride of scenarios below the failed scenario fails with the same error
    void append_stride_failure(PGM_Handle& handle, std::exception const& ex, Idx error_code) const {
        handle_regular_error(handle, ex, PGM_batch_error);
        append_range(handle.failed_scenarios, std::views::iota(scenario_offset_, scenario_offset_ + stride_size_));
        append_range(handle.batch_error_codes, std::views::repeat(error_code, stride_size_));
        append_range(handle.batch_errs, std::views::repeat(ex.what(), stride_size_));
    }

    Idx scenario_offset_{};
    Idx stride_size_{};
};

Idx get_batch_dimension(ConstDataset const* batch_dataset) {
    Idx dimension = 0;
    ConstDataset const* safe_batch_dataset = safe_ptr_maybe_nullptr(batch_dataset);
    while (safe_batch_dataset != nullptr) {
        ++dimension;
        safe_batch_dataset =
            safe_ptr_maybe_nullptr(safe_ptr_get(safe_batch_dataset).get_next_cartesian_product_dimension());
    }
    return dimension;
}

Idx get_stride_size(ConstDataset const* batch_dataset) {
    Idx size = 1;
    ConstDataset const* current =
        safe_ptr_maybe_nullptr(safe_ptr_get(batch_dataset).get_next_cartesian_product_dimension());
    while (current != nullptr) {
        auto const& safe_current = safe_ptr_get(current);
        size *= safe_current.batch_size();
        current = safe_current.get_next_cartesian_product_dimension();
    }
    return size;
}

// run calculation
void calculate_multi_dimensional_impl(MainModel& model, MainModel::Options const& options,
                                      MutableDataset const& output_dataset, ConstDataset const* batch_dataset) {
    // for dimension < 2 (one-time or 1D batch), call implementation directly
    if (auto const batch_dimension = get_batch_dimension(batch_dataset); batch_dimension < 2) {
        calculate_single_batch_dimension_impl(model, options, output_dataset, batch_dataset);
        return;
    }

    auto const& safe_batch_dataset = safe_ptr_get(batch_dataset);

    // get stride size of the rest of dimensions
    Idx const first_batch_size = safe_batch_dataset.batch_size();
    Idx const stride_size = get_stride_size(batch_dataset);

    PGM_Handle local_handle{};

    // loop over the first dimension batch
    for (Idx i = 0; i < first_batch_size; ++i) {
        // not call_with_catch: it resets the handle, which would erase the failures of the previous passes
        try {
            // create sliced datasets for the rest of dimensions
            ConstDataset const single_update_dataset = safe_batch_dataset.get_individual_scenario(i);
            MutableDataset const sliced_output_dataset =
                output_dataset.get_slice_scenario(i * stride_size, (i + 1) * stride_size);

            // create a model copy
            MainModel local_model{model};

            // apply the update
            local_model.update_components<permanent_update_t>(single_update_dataset);

            // recursive call
            calculate_multi_dimensional_impl(local_model, options, sliced_output_dataset,
                                             safe_batch_dataset.get_next_cartesian_product_dimension());
        } catch (...) { // NOSONAR(S2738)
            MDBatchExceptionHandler{i * stride_size, stride_size}(local_handle);
        }
    }

    if (local_handle.err_code != PGM_no_error) {
        throw BatchCalculationError{
            std::move(local_handle.err_msg), std::move(local_handle.failed_scenarios),
            local_handle.batch_error_codes | std::views::transform([](auto code) {
                // Convert the underlying integer representation to the enum type.
                // Although it costs an extra copy, it ensures that the "default"
                // one-dimensional batch calculation error codes are still efficiently stored.
                return unsafe_enum<PowerGridErrorCode>(
                    code, "Here, the C API implementation is also its own user, and we already converted safely from "
                          "PowerGridErrorCode to PGM_ErrorCode, meaning we can safely convert back to "
                          "PowerGridErrorCode.");
            }) | std::ranges::to<std::vector<PowerGridErrorCode>>(),
            std::move(local_handle.batch_errs)};
    }
}

void calculate_impl(MainModel& model, PGM_Options const& options, MutableDataset const& output_dataset,
                    ConstDataset const* batch_dataset) {
    check_calculate_valid_options(options);
    auto const extracted_options = extract_calculation_options(options);

    check_experimental_support(options.experimental_features, model, extracted_options, batch_dataset, output_dataset);

    calculate_multi_dimensional_impl(model, extracted_options, output_dataset, batch_dataset);
}

} // namespace

// run calculation
void PGM_calculate(PGM_Handle* handle, PGM_PowerGridModel* model, PGM_Options const* opt,
                   PGM_MutableDataset const* output_dataset, PGM_ConstDataset const* batch_dataset) noexcept {
    call_with_catch(
        handle,
        [handle, model, opt, output_dataset, batch_dataset] {
            auto& cpp_model = safe_ptr_get(cast_to_cpp(model));
            auto& logger = get_logger(safe_ptr_get(handle).logger);
            Timer const timer{logger, LogEvent::total};
            // Log to the handle passed to this call, not the handle the model was created with.
            ScopedModuleLogger const logger_guard{cpp_model, logger};
            calculate_impl(cpp_model, safe_ptr_get(opt), safe_ptr_get(cast_to_cpp(output_dataset)),
                           safe_ptr_maybe_nullptr(cast_to_cpp(batch_dataset)));
        },
        batch_exception_handler);
}

// destroy model
void PGM_destroy_model(PGM_PowerGridModel* model) noexcept { destroy(cast_to_cpp(model)); }
