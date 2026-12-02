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
#include <chrono>
#include <concepts>
#include <format>
#include <functional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>
#endif

namespace power_grid_model {
namespace common::logging {
class TextLogger : public Logger {
    using FlushHandler = std::function<void(std::string)>;

    std::stringstream data_;
    FlushHandler flush_handler_;

  public:
    inline TextLogger() = default;
    inline TextLogger(FlushHandler flush_handler) : flush_handler_{std::move(flush_handler)} {}

    inline TextLogger(TextLogger const&) = delete;
    inline TextLogger(TextLogger&& other) noexcept
        : data_(std::exchange(other.data_, {})), flush_handler_(std::exchange(other.flush_handler_, {})) {}

    inline TextLogger& operator=(TextLogger const&) = delete;
    inline TextLogger& operator=(TextLogger&& other) noexcept {
        if (this != &other) {
            data_ = std::exchange(other.data_, {});
            flush_handler_ = std::exchange(other.flush_handler_, {});
        }
        return *this;
    }
    inline ~TextLogger() override {
        // exception swallowing: we try to flush if possible. If not possible, clear data and ignore log
        try {
            // only flush if there is a handler and there are contents to flush
            if (flush_handler_ && !data_.view().empty()) { // only flush if there are contents and a handler
                flush();
                return;
            }
        } catch (...) { // NOSONAR(S2738) // NOLINT
            // fallthrough to clear. log is ignored
        }
        clear_content();
    };

    inline void log(LogEvent tag) override { log_impl(tag, ""); }
    inline void log(LogEvent tag, double value) override { log_impl(tag, std::to_string(value)); }
    inline void log(LogEvent tag, Idx value) override { log_impl(tag, std::to_string(value)); }
    inline void log(LogEvent tag, std::string_view message) override { log_impl(tag, message); }
    [[nodiscard]] inline bool should_log(LogEvent /*tag*/) const override { return true; }

    using Logger::log;

  private:
    static inline auto timestamp() {
        using namespace std::chrono;
        const auto now = system_clock::now();
        const auto sec = floor<seconds>(now);
        const auto ms = duration_cast<milliseconds>(now - sec).count();

        // Z stands for UTC time zone
        // format example: 2026-04-25 14:00:00.000Z
        return std::format("{:%F %T}.{:03}Z", sec, ms);
    }

    template <typename T> inline void log_impl(LogEvent tag, T&& value) {
        data_ << std::format("[{}] Tag:{}: {}\n", timestamp(), std::to_underlying(tag), std::forward<T>(value));
    }

  public:
    inline void clear_content() {
        data_.str(""); // clear content
        data_.clear(); // reset error flags
    }
    inline std::string report() const { return data_.str(); }
    inline std::string_view report_view() const { return data_.view(); }
    inline void flush() {
        if (flush_handler_) {
            // exception swallowing: if the handler throws, we leave the logger in valid state and the caller handles it
            try {
                auto buffer = data_.str();
                flush_handler_(std::move(buffer));
            } catch (...) {      // NOSONAR(S2738)
                clear_content(); // leave logger in valid state and discard report content
                throw;           // rethrow to let caller handle it
            }
        }
        clear_content(); // if no handler, discard log content
    }

    inline TextLogger& merge_into(TextLogger& destination) const {
        if (&destination == this) {
            return destination; // nothing to do
        }
        destination.data_ << data_.view();
        return destination;
    }
};

class MultiThreadedTextLogger : public MultiThreadedLoggerImpl<TextLogger> {
  public:
    using MultiThreadedLoggerImpl<TextLogger>::MultiThreadedLoggerImpl;

    inline std::string report() const { return get().report(); }
    inline std::string_view report_view() const { return get().report_view(); }
    inline void flush() { get().flush(); }

  protected:
    inline std::string snapshot_thread_unsafe_impl() const override { return get().report(); }
    inline void clear_content_thread_unsafe_impl() override { get().clear_content(); }
};
} // namespace common::logging

using common::logging::MultiThreadedTextLogger;
using common::logging::TextLogger;
} // namespace power_grid_model
