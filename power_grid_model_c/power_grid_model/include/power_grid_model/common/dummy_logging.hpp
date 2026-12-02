// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#ifndef PGM_CXX_MODULE_PURVIEW
#include "common.hpp"
#include "logging.hpp"
#endif

#ifndef PGM_CXX_MODULE_PURVIEW
#include <concepts>
#include <string_view>
#endif

namespace power_grid_model::common::logging {
class NoLogger : public Logger {
  public:
    using Logger::log;

    inline void log(LogEvent /*tag*/) override { /* no logging */ }
    inline void log(LogEvent /*tag*/, std::string_view /*message*/) override { /* no logging */ }
    inline void log(LogEvent /*tag*/, double /*value*/) override { /* no logging */ }
    inline void log(LogEvent /*tag*/, Idx /*value*/) override { /* no logging */ }
    inline void log(std::string_view /*message*/) const { /* no logging */ }
    [[nodiscard]] inline bool should_log(LogEvent /*tag*/) const override { return false; }
    template <std::derived_from<Logger> T> inline T& merge_into(T& destination) const { return destination; }
};

} // namespace power_grid_model::common::logging
