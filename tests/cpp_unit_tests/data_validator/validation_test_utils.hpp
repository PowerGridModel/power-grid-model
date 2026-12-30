// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <power_grid_model/auxiliary/dataset.hpp>
#include <power_grid_model/auxiliary/meta_data.hpp>
#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/three_phase_tensor.hpp>
#include <power_grid_model/validation/rules.hpp>

#include <array>
#include <cstddef>
#include <span>

namespace power_grid_model::validation::test {

struct TestInput {
    static constexpr char const* id_name = "id";
    static constexpr char const* other_name = "other";
    static constexpr char const* value_name = "value";
    static constexpr char const* asym_value_name = "asym_value";

    ID id{na_IntID};
    double other{nan}; // to test whether different layouts are handled correctly
    double value{nan};
    RealValue<asymmetric_t> asym_value{nan};
};

struct TestUpdate {
    static constexpr char const* id_name = "id";
    static constexpr char const* value_name = "value";
    static constexpr char const* asym_value_name = "asym_value";

    ID id{na_IntID};
    double value{nan};
    RealValue<asymmetric_t> asym_value{nan};
};

struct TestComponent {
    using InputType = TestInput;
    using UpdateType = TestUpdate;

    static constexpr char const* name = "test";
};

struct TestComponent2 {
    using InputType = TestInput;
    using UpdateType = TestUpdate;

    static constexpr char const* name = "test_2";
};

struct TestComponent3 {
    using InputType = TestInput;
    using UpdateType = TestUpdate;

    static constexpr char const* name = "test_3";
};

namespace detail {

inline constexpr std::array<meta_data::MetaAttribute, 3> test_input_attributes{
    meta_data::MetaAttribute{.name = TestInput::id_name,
                             .ctype = meta_data::ctype_v<ID>,
                             .offset = offsetof(TestInput, id),
                             .size = sizeof(ID),
                             .component_size = sizeof(TestInput)},
    meta_data::MetaAttribute{.name = TestInput::value_name,
                             .ctype = meta_data::ctype_v<double>,
                             .offset = offsetof(TestInput, value),
                             .size = sizeof(double),
                             .component_size = sizeof(TestInput)},
    meta_data::MetaAttribute{.name = TestInput::asym_value_name,
                             .ctype = meta_data::ctype_v<RealValue<asymmetric_t>>,
                             .offset = offsetof(TestInput, asym_value),
                             .size = sizeof(RealValue<asymmetric_t>),
                             .component_size = sizeof(TestInput)},
};

inline constexpr std::array<meta_data::MetaAttribute, 3> test_update_attributes{
    meta_data::MetaAttribute{.name = TestUpdate::id_name,
                             .ctype = meta_data::ctype_v<ID>,
                             .offset = offsetof(TestUpdate, id),
                             .size = sizeof(ID),
                             .component_size = sizeof(TestUpdate)},
    meta_data::MetaAttribute{.name = TestUpdate::value_name,
                             .ctype = meta_data::ctype_v<double>,
                             .offset = offsetof(TestUpdate, value),
                             .size = sizeof(double),
                             .component_size = sizeof(TestUpdate)},
    meta_data::MetaAttribute{.name = TestUpdate::asym_value_name,
                             .ctype = meta_data::ctype_v<RealValue<asymmetric_t>>,
                             .offset = offsetof(TestUpdate, asym_value),
                             .size = sizeof(RealValue<asymmetric_t>),
                             .component_size = sizeof(TestUpdate)},
};

inline constexpr std::array<meta_data::MetaComponent, 3> test_input_components{
    meta_data::MetaComponent{.name = TestComponent::name,
                             .size = sizeof(TestInput),
                             .alignment = alignof(TestInput),
                             .attributes = std::span<meta_data::MetaAttribute const>{test_input_attributes}},
    meta_data::MetaComponent{.name = TestComponent2::name,
                             .size = sizeof(TestInput),
                             .alignment = alignof(TestInput),
                             .attributes = std::span<meta_data::MetaAttribute const>{test_input_attributes}},
    meta_data::MetaComponent{.name = TestComponent3::name,
                             .size = sizeof(TestInput),
                             .alignment = alignof(TestInput),
                             .attributes = std::span<meta_data::MetaAttribute const>{test_input_attributes}},
};

inline constexpr std::array<meta_data::MetaComponent, 3> test_update_components{
    meta_data::MetaComponent{.name = TestComponent::name,
                             .size = sizeof(TestUpdate),
                             .alignment = alignof(TestUpdate),
                             .attributes = std::span<meta_data::MetaAttribute const>{test_update_attributes}},
    meta_data::MetaComponent{.name = TestComponent2::name,
                             .size = sizeof(TestUpdate),
                             .alignment = alignof(TestUpdate),
                             .attributes = std::span<meta_data::MetaAttribute const>{test_update_attributes}},
    meta_data::MetaComponent{.name = TestComponent3::name,
                             .size = sizeof(TestUpdate),
                             .alignment = alignof(TestUpdate),
                             .attributes = std::span<meta_data::MetaAttribute const>{test_update_attributes}},
};

inline constexpr std::array<meta_data::MetaDataset, 3> test_datasets{
    meta_data::MetaDataset{.name = "input",
                           .components = std::span<meta_data::MetaComponent const>{test_input_components}},
    meta_data::MetaDataset{.name = "update",
                           .components = std::span<meta_data::MetaComponent const>{test_update_components}},
    meta_data::MetaDataset{.name = "sym_output", .components = std::span<meta_data::MetaComponent const>{}},
};

inline constexpr meta_data::MetaData test_meta_data{.datasets = std::span<meta_data::MetaDataset const>{test_datasets}};

} // namespace detail

inline ConstDataset make_empty_dataset(bool is_batch, char const* dataset_type, Idx batch_size = 1) {
    return {is_batch, batch_size, dataset_type, detail::test_meta_data};
}

class CountingRule {
  public:
    static constexpr RuleCode code{RuleCode::infinity};

    CountingRule(int& calls, bool result) : calls_{&calls}, result_{result} {}

    template <class Value> bool operator()(Value const& /*unused*/) const {
        ++(*calls_);
        return result_;
    }

  private:
    int* calls_;
    bool result_;
};

struct MockIsNanRule {
    static constexpr RuleCode code{RuleCode::missing_value};

    template <class Value> bool operator()(Value const& value) const { return is_nan(value); }
};
inline constexpr MockIsNanRule mock_is_nan;

struct MockIsNegativeRule {
    static constexpr RuleCode code{RuleCode::not_greater_than_zero};

    template <class Value> bool operator()(Value const& value) const { return value < Value{0}; }
};
inline constexpr MockIsNegativeRule mock_is_negative;

} // namespace power_grid_model::validation::test
