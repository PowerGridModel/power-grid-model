// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#ifndef PGM_CXX_MODULE_PURVIEW
#include "common.hpp"
#include "logging.hpp"
#endif

#ifndef PGM_CXX_MODULE_PURVIEW
#include <algorithm>
#include <memory>
#include <string_view>
#include <vector>
#endif

namespace power_grid_model::common::logging {

// Owns a list of child loggers (created by MultiThreadedCompositeLogger::create_child) and fans all log calls out to
// each of them. The children are owned by this logger; their lifetimes are tied to this object.
class CompositeChildLogger : public Logger {
  public:
    explicit inline CompositeChildLogger(std::vector<std::unique_ptr<Logger>> children) : children_{std::move(children)} {}

    using Logger::log;

    inline void log(LogEvent tag) override { log_all(tag); }
    inline void log(LogEvent tag, std::string_view message) override { log_all(tag, message); }
    inline void log(LogEvent tag, double value) override { log_all(tag, value); }
    inline void log(LogEvent tag, Idx value) override { log_all(tag, value); }

    [[nodiscard]] inline bool should_log(LogEvent tag) const override {
        return std::ranges::any_of(children_, [tag](auto const& child) { return child->should_log(tag); });
    }

  private:
    std::vector<std::unique_ptr<Logger>> children_;

    template <typename... Args> inline void log_all(Args const&... args) {
        for (auto const& child : children_) {
            child->log(args...);
        }
    }
};

// Owning fan-out MultiThreadedLogger. Holds shared ownership of MultiThreadedLogger instances and forwards
// all log calls to each. create_child() creates a CompositeChildLogger that owns one child per registered logger.
//
// Lifetime contract: each registered logger is kept alive by this composite for as long as it remains
// registered (shared ownership), regardless of whether any other owner (e.g. a C API wrapper) has released
// its own reference. This is what makes destroying the wrapper while still registered safe.
// Dedupe: registering the same logger twice is a no-op (idempotent, consistent with logging conventions).
// UB: modifying the logger list while a calculation is in progress.
class MultiThreadedCompositeLogger : public MultiThreadedLogger {
  public:
    inline MultiThreadedCompositeLogger() = default;
    explicit inline MultiThreadedCompositeLogger(std::vector<std::shared_ptr<MultiThreadedLogger>> loggers)
        : loggers_{std::move(loggers)} {}

    // Add/remove a logger. The object address is unchanged so any existing reference_wrapper
    // pointing to this composite remains valid. Do not call while a calculation is in progress.
    inline void add(std::shared_ptr<MultiThreadedLogger> logger) {
        if (logger == nullptr) {
            return; // defensively ignore null registrations
        }
        if (std::ranges::any_of(loggers_, [&](auto const& existing) { return existing.get() == logger.get(); })) {
            return; // already registered — dedupe silently, consistent with logging API conventions
        }
        loggers_.push_back(std::move(logger));
    }
    inline void remove(MultiThreadedLogger const* logger) {
        if (logger == nullptr) {
            return; // defensively ignore null removals but it should be unreachable.
        }
        if (auto it = std::ranges::find_if(loggers_, [&](auto const& existing) { return existing.get() == logger; });
            it != loggers_.end()) {
            loggers_.erase(it);
        }
    }
    inline void reset() { loggers_.clear(); }

    inline std::unique_ptr<Logger> create_child() override {
        std::vector<std::unique_ptr<Logger>> child_loggers;
        child_loggers.reserve(loggers_.size());
        for (auto const& logger : loggers_) {
            child_loggers.push_back(logger->create_child());
        }
        return std::make_unique<CompositeChildLogger>(std::move(child_loggers));
    }

    inline void log(LogEvent tag) override { log_all(tag); }
    inline void log(LogEvent tag, std::string_view message) override { log_all(tag, message); }
    inline void log(LogEvent tag, double value) override { log_all(tag, value); }
    inline void log(LogEvent tag, Idx value) override { log_all(tag, value); }

    [[nodiscard]] inline bool should_log(LogEvent tag) const override {
        return std::ranges::any_of(loggers_, [tag](auto const& logger) { return logger->should_log(tag); });
    }

    using MultiThreadedLogger::log;

    // Fan out clear_content() to every registered logger.
    inline void clear_content() override {
        for (auto const& logger : loggers_) {
            logger->clear_content();
        }
    }

    [[nodiscard]] inline bool empty() const { return loggers_.empty(); }

  private:
    std::vector<std::shared_ptr<MultiThreadedLogger>> loggers_; // owning

    template <typename... Args> inline void log_all(Args const&... args) {
        for (auto const& logger : loggers_) {
            logger->log(args...);
        }
    }
};

} // namespace power_grid_model::common::logging
