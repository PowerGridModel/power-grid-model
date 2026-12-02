// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#ifndef PGM_CXX_MODULE_PURVIEW
#include "../auxiliary/input.hpp"
#include "../auxiliary/output.hpp"
#include "../auxiliary/update.hpp"
#include "../common/common.hpp"
#include "../common/enum.hpp"
#endif

namespace power_grid_model {

constexpr IntS status_to_int(bool status) { return status ? IntS{1} : IntS{0}; }

class Base {
  public:
    using InputType = BaseInput;
    using UpdateType = BaseUpdate;
    template <symmetry_tag sym> using OutputType = BaseOutput;
    using ShortCircuitOutputType = BaseOutput;

    static constexpr char const* name = "base";
    virtual ComponentType math_model_type() const = 0;

    explicit inline Base(BaseInput const& base_input) : id_{base_input.id} {}
    virtual inline ~Base() = default;
    constexpr inline ID id() const noexcept { return id_; }
    constexpr inline BaseOutput base_output(bool is_energized) const {
        return BaseOutput{.id = id_, .energized = status_to_int(is_energized)};
    }
    virtual bool energized(bool is_connected_to_source) const = 0;

    inline Base(Base&&) = default;
    inline Base& operator=(Base&&) = default;

  protected:
    inline Base(Base const&) = default;
    inline Base& operator=(Base const&) = default;

  private:
    ID id_;
};

} // namespace power_grid_model
