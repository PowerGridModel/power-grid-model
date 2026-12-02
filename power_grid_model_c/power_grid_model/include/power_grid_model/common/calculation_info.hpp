// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#ifndef PGM_CXX_MODULE_PURVIEW
#include "common.hpp"
#include "logging.hpp"
#include "multi_threaded_logging.hpp"
#endif

#ifndef PGM_CXX_MODULE_PURVIEW
#include <algorithm>
#include <concepts>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#endif

namespace power_grid_model {
namespace common::logging {
class CalculationInfo : public Logger {
    using Data = std::map<LogEvent, double>;

  public:
    using Logger::log;
    using Report = std::add_lvalue_reference_t<std::add_const_t<Data>>;
    static_assert(std::same_as<Report, Data const&>);

    inline CalculationInfo() = default;
    inline CalculationInfo(CalculationInfo const&) = default;
    inline CalculationInfo(CalculationInfo&&) noexcept = default;
    inline CalculationInfo& operator=(CalculationInfo const&) = default;
    inline CalculationInfo& operator=(CalculationInfo&&) noexcept = default;
    inline ~CalculationInfo() override = default;

    inline void log(LogEvent /*tag*/) override { /* ignore all such events for now */ }
    inline void log(LogEvent /*tag*/, std::string_view /*message*/) override { /* ignore all such events for now */ }
    inline void log(LogEvent tag, double value) override { log_impl(tag, value); }
    inline void log(LogEvent tag, Idx value) override { log_impl(tag, static_cast<double>(value)); }
    inline void log(std::string_view /*message*/) const { /* ignore all such events for now */ }
    [[nodiscard]] inline bool should_log(LogEvent /*tag*/) const override {
        return false; // only numeric events are recorded, so lazy messages are never needed
    }

  private:
    Data data_;

    inline void log_impl(LogEvent tag, double value) {
        using enum LogEvent;

        switch (tag) {
        case total:
        case build_model:
        case total_single_calculation_in_thread:
        case total_batch_calculation_in_thread:
        case copy_model:
        case update_model:
        case restore_model:
        case scenario_exception:
        case recover_from_bad:
        case prepare:
        case create_math_solver:
        case math_calculation:
        case math_solver:
        case initialize_calculation:
        case preprocess_measured_value:
        case prepare_matrix:
        case prepare_matrix_including_prefactorization:
        case prepare_matrices:
        case initialize_voltages:
        case calculate_rhs:
        case prepare_lhs_rhs:
        case solve_sparse_linear_equation:
        case solve_sparse_linear_equation_prefactorized:
        case iterate_unknown:
        case calculate_math_result:
        case produce_output:
            accumulate_log(tag, value);
            return;
        case iterative_pf_solver_max_num_iter:
        case max_num_iter:
            maximize_log(tag, value);
            return;
        default:
            return;
        }
    }
    inline void accumulate_log(LogEvent tag, double value) { data_[tag] += value; }
    inline void maximize_log(LogEvent tag, double value) {
        auto& stored_value = data_[tag];
        stored_value = std::max(value, stored_value);
    }

  public:
    inline Report report() const { return data_; }
    inline void clear_content() { data_.clear(); }

    inline std::string string_report() const {
        std::ostringstream result;
        for (auto const& [tag, value] : data_) {
            // Each line has format: EVENT_CODE\tVALUE
            result << std::to_underlying(tag) << '\t' << value << '\n';
        }
        return std::move(result).str();
    }

    template <std::derived_from<Logger> T> inline T& merge_into(T& destination) const {
        if (&destination == this) {
            return destination; // nothing to do
        }
        for (const auto& [tag, value] : report()) {
            destination.log(tag, value);
        }
        return destination;
    }
};

class MultiThreadedCalculationInfo : public MultiThreadedLoggerImpl<CalculationInfo> {
  public:
    using MultiThreadedLoggerImpl<CalculationInfo>::MultiThreadedLoggerImpl;
    using Report = CalculationInfo::Report;

    inline Report report() const { return get().report(); }
    inline std::string string_report() const { return get().string_report(); }

  protected:
    inline std::string snapshot_thread_unsafe_impl() const override { return get().string_report(); }
    inline void clear_content_thread_unsafe_impl() override { get().clear_content(); }
};
} // namespace common::logging

using common::logging::CalculationInfo;
using common::logging::MultiThreadedCalculationInfo;
} // namespace power_grid_model
