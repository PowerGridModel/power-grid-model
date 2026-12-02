// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#ifndef PGM_CXX_MODULE_PURVIEW
#include "common.hpp"
#include "dummy_logging.hpp"
#include "logging.hpp"
#endif

#ifndef PGM_CXX_MODULE_PURVIEW
#include <cassert>
#include <concepts>
#include <functional>
#include <memory>
#include <mutex>
#include <string_view>
#include <utility>
#endif

namespace power_grid_model::common::logging {

template <std::derived_from<Logger> LoggerType>
    requires requires(LoggerType& destination, LoggerType const& source) {
        { source.merge_into(destination) };
    }
class MultiThreadedLoggerImpl : public MultiThreadedLogger {
  public:
    class ThreadLogger : public LoggerType {
      public:
        inline ThreadLogger(MultiThreadedLoggerImpl& parent) : parent_{&parent} {}
        inline ThreadLogger(ThreadLogger const& other) : LoggerType{other}, parent_{other.parent_} {};
        inline ThreadLogger& operator=(ThreadLogger const& other) {
            if (this != &other) {
                LoggerType::operator=(other);
                parent_ = other.parent_;
            }
            return *this;
        };
        inline ThreadLogger(ThreadLogger&& other) noexcept
            : LoggerType{std::move(static_cast<LoggerType&&>(other))}, parent_{other.parent_} {};
        inline ThreadLogger& operator=(ThreadLogger&& other) noexcept {
            if (this != &other) {
                parent_ = std::exchange(other.parent_, nullptr);
                LoggerType::operator=(std::move(other));
            }
            return *this;
        };
        inline ~ThreadLogger() noexcept override {
            try {
                sync();
            } catch (...) { // NOLINT(bugprone-empty-catch) // NOSONAR
                // we can't sync so we need to ignore the error
            }
        }
        inline void sync() const { parent_->sync(*this); }

      private:
        MultiThreadedLoggerImpl* parent_;
    };

    inline MultiThreadedLoggerImpl() = default;
    template <typename... Args>
        requires(sizeof...(Args) > 0 &&
                 !std::derived_from<std::remove_cvref_t<std::tuple_element_t<0, std::tuple<Args...>>>,
                                    MultiThreadedLoggerImpl> &&
                 std::constructible_from<LoggerType, Args...>)
    explicit inline MultiThreadedLoggerImpl(Args&&... args) : log_(std::forward<Args>(args)...) {}

    inline std::unique_ptr<Logger> create_child() override { return std::make_unique<ThreadLogger>(*this); }
    inline LoggerType& get() { return log_; }
    inline LoggerType const& get() const { return log_; }

    inline void log(LogEvent tag) override { log_.log(tag); }
    inline void log(LogEvent tag, std::string_view message) override { log_.log(tag, message); }
    inline void log(LogEvent tag, double value) override { log_.log(tag, value); }
    inline void log(LogEvent tag, Idx value) override { log_.log(tag, value); }

    [[nodiscard]] inline bool should_log(LogEvent tag) const override { return log_.should_log(tag); }

    using MultiThreadedLogger::log;

    // Lock-safe overrides. Marked final so subclasses cannot bypass the lock; override
    // snapshot_thread_unsafe_impl / clear_content_thread_unsafe_impl instead to add type-specific behaviour.
    inline void get_output(std::function<void(std::string_view)> const& fn) const final {
        // Snapshot under the lock, then call fn without the lock so user callbacks
        // cannot re-enter logger APIs and deadlock on the non-recursive mutex.
        std::string const snapshot = [&] {
            std::scoped_lock const lock{mutex_};
            return snapshot_thread_unsafe_impl();
        }();
        fn(snapshot);
    }
    inline void clear_content() final {
        std::scoped_lock const lock{mutex_};
        clear_content_thread_unsafe_impl();
    }

  protected:
    // Snapshot implementation. Thread-safety must be handled by the caller
    virtual inline std::string snapshot_thread_unsafe_impl() const {
        return {
            // The default logger has no state to snapshot; stateful loggers override this hook.
        };
    }
    virtual inline void clear_content_thread_unsafe_impl() {
        // The default logger has no content to clear; stateful loggers override this hook.
    }

  private:
    friend class ThreadLogger;

    LoggerType log_;
    // Mutable to enable locking in const methods like snapshot_thread_unsafe_impl and get_output.
    mutable std::mutex mutex_;

    inline void sync(ThreadLogger const& logger) {
        assert(&logger != &log_);

        std::scoped_lock const lock{mutex_};
        logger.merge_into(log_);
    }
};

using NoMultiThreadedLogger = MultiThreadedLoggerImpl<NoLogger>;

} // namespace power_grid_model::common::logging
