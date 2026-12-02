// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

// batch dispatch interface class

#ifndef PGM_CXX_MODULE_PURVIEW
#include "common/common.hpp"
#include "common/logging.hpp"
#endif

#ifndef PGM_CXX_MODULE_PURVIEW
#include <concepts>
#include <utility>
#endif

namespace power_grid_model {
class JobInterface {
  public:
    // the multiple  NOSONARs are used to avoid the complaints about the unnamed concepts
    template <typename Self, typename ResultDataset>
    inline void calculate(this Self& self, ResultDataset const& result_data, Idx pos, Logger& logger)
        requires requires { // NOSONAR
            { self.calculate_impl(result_data, pos, logger) } -> std::same_as<void>;
        }
    {
        return self.calculate_impl(result_data, pos, logger);
    }

    template <typename Self, typename ResultDataset>
    inline void calculate(this Self& self, ResultDataset const& result_data, Logger& logger) {
        self.calculate(result_data, Idx{}, logger);
    }

    template <typename Self>
    inline void cache_calculate(this Self& self, Logger& logger)
        requires requires { // NOSONAR
            { self.cache_calculate_impl(logger) } -> std::same_as<void>;
        }
    {
        return self.cache_calculate_impl(logger);
    }

    template <typename Self, typename UpdateDataset>
    inline void prepare_job_dispatch(this Self& self, UpdateDataset const& update_data)
        requires requires { // NOSONAR
            { self.prepare_job_dispatch_impl(update_data) } -> std::same_as<void>;
        }
    {
        return self.prepare_job_dispatch_impl(update_data);
    }

    template <typename Self, typename UpdateDataset>
    inline void setup(this Self& self, UpdateDataset const& update_data, Idx scenario_idx)
        requires requires { // NOSONAR
            { self.setup_impl(update_data, scenario_idx) } -> std::same_as<void>;
        }
    {
        return self.setup_impl(update_data, scenario_idx);
    }

    template <typename Self>
    inline void winddown(this Self& self)
        requires requires { // NOSONAR
            { self.winddown_impl() } -> std::same_as<void>;
        }
    {
        return self.winddown_impl();
    }

  protected:
    inline JobInterface() = default;
    inline JobInterface(const JobInterface& /*other*/) = default;
    inline JobInterface& operator=(const JobInterface& /*other*/) = default;
    inline JobInterface(JobInterface&& /*other*/) noexcept = default;
    inline JobInterface& operator=(JobInterface&& /*other*/) noexcept = default;
    inline ~JobInterface() = default;
};

} // namespace power_grid_model
