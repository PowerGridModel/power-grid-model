// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#ifndef PGM_CXX_MODULE_PURVIEW
#include "logging.hpp"
#endif

#ifndef PGM_CXX_MODULE_PURVIEW
#include <chrono>
#include <utility>
#endif

namespace power_grid_model {

// high resolution clock is not guaranteed to be monotonic or steady, it's implementation dependent and it's usually an
// alias for either system clock or steady clock. system clock is not guaranteed to be steady and may be adjusted
// (unintentionally). steady clock is guaranteed to be monotonic and not subject to adjustments.
// steady clock, however, should not be used for measuring time points, as it's not related to a wall clock.
// instead, it should be exclusively used for measuring time intervals
using Stopwatch = std::chrono::steady_clock;
using Duration = std::chrono::duration<double>;

class Timer {
  private:
    Logger* log_;
    LogEvent code_;
    Stopwatch::time_point start_;

  public:
    inline Timer() : log_{nullptr}, code_{LogEvent::unknown} {};
    inline Timer(Logger& log, LogEvent code) : log_{&log}, code_{code}, start_{Stopwatch::now()} {}

    inline Timer(Timer const&) = delete;
    inline Timer(Timer&& other) noexcept
        : log_{std::exchange(other.log_, nullptr)}, code_{other.code_}, start_{other.start_} {}
    inline Timer& operator=(Timer const&) = delete;

    inline Timer& operator=(Timer&& timer) noexcept {
        // Stop the current timer
        stop();

        // Copy/move members
        log_ = timer.log_;
        code_ = timer.code_;
        start_ = timer.start_;

        // Disable original timer
        timer.log_ = nullptr;

        // Return reference
        return *this;
    }

    inline ~Timer() {
        if (log_ != nullptr) {
            stop();
        }
    }

    inline void stop() {
        if (log_ != nullptr) {
            auto const now = Stopwatch::now();
            auto const duration = Duration(now - start_);
            log_->log(code_, duration.count());
            log_ = nullptr;
        }
    }
};

} // namespace power_grid_model
