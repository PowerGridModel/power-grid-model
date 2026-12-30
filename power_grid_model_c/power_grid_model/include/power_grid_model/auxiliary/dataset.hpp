// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

// handle dataset and buffer related stuff

#include "dataset_fwd.hpp"
#include "meta_data.hpp"

#include "../common/common.hpp"
#include "../common/counting_iterator.hpp"
#include "../common/exception.hpp"
#include "../common/iterator_facade.hpp"
#include "../common/typing.hpp"

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <functional>
#include <iterator>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace power_grid_model {

namespace meta_data {

template <dataset_type_tag T>
constexpr bool is_data_mutable_v = std::same_as<T, mutable_dataset_t> || std::same_as<T, writable_dataset_t>;
template <dataset_type_tag T> constexpr bool is_indptr_mutable_v = std::same_as<T, writable_dataset_t>;

static_assert(dataset_type_tag<const_dataset_t>);
static_assert(dataset_type_tag<mutable_dataset_t>);
static_assert(dataset_type_tag<writable_dataset_t>);
static_assert(!is_data_mutable_v<const_dataset_t>);
static_assert(is_data_mutable_v<mutable_dataset_t>);
static_assert(is_data_mutable_v<writable_dataset_t>);
static_assert(!is_indptr_mutable_v<const_dataset_t>);
static_assert(!is_indptr_mutable_v<mutable_dataset_t>);
static_assert(is_indptr_mutable_v<writable_dataset_t>);

struct ComponentInfo {
    MetaComponent const* component;
    // for non-uniform component, this is -1, we use indptr to describe the elements per scenario
    Idx elements_per_scenario{};
    Idx total_elements{};
    // whether there is a subset of meaningful attributes that was deduced from the dataset
    bool has_attribute_indications{false};
    // this is not redundant as we use them for aggregate intialization
    // NOLINTNEXTLINE(readability-redundant-member-init)
    std::vector<MetaAttribute const*> attribute_indications{};
};

struct DatasetInfo {
    bool is_batch{false};
    Idx batch_size{1}; // for single dataset, the batch size is one
    MetaDataset const* dataset{nullptr};
    std::vector<ComponentInfo> component_info;
};
template <class Data> struct AttributeBuffer {
    Data* data{nullptr};
    MetaAttribute const* meta_attribute{nullptr};
    bool is_c_order{true};
    Idx stride{1};
};

template <typename T, dataset_type_tag dataset_type>
class ColumnarAttributeRange : public std::ranges::view_interface<ColumnarAttributeRange<T, dataset_type>> {
  public:
    using Data = std::conditional_t<is_data_mutable_v<dataset_type>, void, void const>;

    class iterator;

    class Proxy {
      public:
        using value_type = std::remove_const_t<T>;

        Proxy() = default;
        Proxy(Idx idx, std::span<AttributeBuffer<Data> const> attribute_buffers)
            : idx_{idx}, attribute_buffers_{std::move(attribute_buffers)} {}

        Proxy& operator=(value_type const& value)
            requires is_data_mutable_v<dataset_type>
        {
            for (auto const& attribute_buffer : attribute_buffers_) {
                assert(attribute_buffer.meta_attribute != nullptr);
                auto const& meta_attribute = *attribute_buffer.meta_attribute;
                ctype_func_selector(
                    meta_attribute.ctype, [&value, &attribute_buffer, &meta_attribute, this]<typename AttributeType> {
                        if constexpr (sizeof(AttributeType) <= sizeof(value_type)) {
                            AttributeType* buffer_ptr = reinterpret_cast<AttributeType*>(attribute_buffer.data) + idx_;
                            auto const& attribute_ref = meta_attribute.template get_attribute<AttributeType const>(
                                reinterpret_cast<RawDataConstPtr>(&value));
                            *buffer_ptr = attribute_ref;
                        } else {
                            assert(false && "ColumnarAttributeRange::operator= AttributeType not equal to value_type!");
                        }
                    });
            }
            return *this;
        }
        operator value_type() const { return get(); }
        value_type get() const {
            value_type result{};
            for (auto const& attribute_buffer : attribute_buffers_) {
                assert(attribute_buffer.meta_attribute != nullptr);
                auto const& meta_attribute = *attribute_buffer.meta_attribute;
                ctype_func_selector(meta_attribute.ctype, [&result, &attribute_buffer, &meta_attribute,
                                                           idx = idx_]<typename AttributeType> {
                    if constexpr (sizeof(AttributeType) <= sizeof(value_type)) {
                        AttributeType const* buffer_ptr =
                            reinterpret_cast<AttributeType const*>(attribute_buffer.data) + idx;
                        auto& attribute_ref =
                            meta_attribute.template get_attribute<AttributeType>(reinterpret_cast<RawDataPtr>(&result));
                        attribute_ref = *buffer_ptr;
                    } else {
                        assert(false && "ColumnarAttributeRange::get AttributeType not equal to value_type!");
                    }
                });
            }
            return result;
        }

      private:
        friend class ColumnarAttributeRange;
        friend class iterator;

        Idx idx_{};
        std::span<AttributeBuffer<Data> const> attribute_buffers_{};
    };

    class iterator : public IteratorFacade {
      public:
        using value_type = std::conditional_t<is_data_mutable_v<dataset_type>, Proxy, Proxy const>;
        using difference_type = Idx;
        using pointer = std::add_pointer_t<value_type>;
        using reference = std::add_lvalue_reference_t<value_type>;

        iterator() : IteratorFacade{*this} {};
        iterator(difference_type idx, std::span<AttributeBuffer<Data> const> attribute_buffers)
            : IteratorFacade{*this}, current_{idx, attribute_buffers} {}

        constexpr auto operator*() -> reference { return current_; }
        constexpr auto operator*() const -> std::add_lvalue_reference_t<std::add_const_t<value_type>> {
            return current_;
        }

        friend constexpr auto operator<=>(iterator const& first, iterator const& second) {
            return first.current_idx() <=> second.current_idx();
        }

        constexpr auto operator+=(difference_type n) -> std::add_lvalue_reference_t<iterator> {
            current_idx() += n;
            return *this;
        }

        friend constexpr auto operator-(iterator const& first, iterator const& second) -> difference_type {
            return first.current_idx() - second.current_idx();
        }

      private:
        constexpr auto current_idx() const { return current_.idx_; }
        constexpr auto& current_idx() { return current_.idx_; }

        Proxy current_;
    };

    ColumnarAttributeRange() = default;
    ColumnarAttributeRange(Idx size, std::span<AttributeBuffer<Data> const> attribute_buffers)
        : size_{size}, attribute_buffers_{std::move(attribute_buffers)} {}
    ColumnarAttributeRange(ColumnarAttributeRange::iterator begin, ColumnarAttributeRange::iterator end)
        : size_{std::distance(begin, end)},
          start_{begin->idx_},
          attribute_buffers_{begin->attribute_buffers_.begin(), begin->attribute_buffers_.end()} {
        assert(begin + std::distance(begin, end) == end);
    }

    constexpr Idx size() const { return size_; }
    constexpr bool empty() const { return size_ == 0; }
    iterator begin() const { return get(0); }
    iterator end() const { return get(size_); }
    auto operator[](Idx idx) const { return *get(idx); }
    template <typename AttributeType>
    std::span<AttributeType const> get_attribute_span(std::string_view attribute_name) const {
        auto const it = std::ranges::find_if(attribute_buffers_, [attribute_name](auto const& buffer) {
            return buffer.meta_attribute->name == attribute_name;
        });
        if (it == attribute_buffers_.end()) {
            return {};
        }
        assert(it->meta_attribute->ctype == ctype_v<AttributeType>);
        return {static_cast<AttributeType const*>(it->data) + start_, static_cast<std::size_t>(size_)};
    }

  private:
    iterator get(Idx idx) const { return iterator{start_ + idx, attribute_buffers_}; }

    Idx size_{};
    Idx start_{};
    std::span<AttributeBuffer<Data> const> attribute_buffers_;
};

namespace detail {
template <typename> inline constexpr bool is_columnar_attribute_range = false;
template <typename T, dataset_type_tag dataset_type>
inline constexpr bool is_columnar_attribute_range<ColumnarAttributeRange<T, dataset_type>> = true;
} // namespace detail

template <typename RangeType>
concept columnar_attribute_range = detail::is_columnar_attribute_range<std::remove_cvref_t<RangeType>>;

template <typename RangeType, typename StructType>
concept row_based_range = std::same_as<std::remove_cvref_t<RangeType>, std::span<StructType const>> ||
                          std::same_as<std::remove_cvref_t<RangeType>, std::span<StructType>>;

template <non_owning_view_c Elements, class StructType, class AttributeType>
    requires columnar_attribute_range<Elements> || row_based_range<Elements, StructType>
inline auto get_attribute_span(Elements const elements, AttributeType StructType::* member,
                               std::string_view attribute_name) {
    if constexpr (columnar_attribute_range<Elements>) {
        // this check is needed as the columnar branch never gets to use member
        static_assert(std::same_as<typename Elements::Proxy::value_type, StructType>);
        return elements.template get_attribute_span<AttributeType>(attribute_name);
    } else {
        // we can't do std::span directly as the attributes of the same type between different components of the same
        // type in row-based format are not contiguous in memory. This provides a lazy view instead.
        return elements | std::views::transform(member);
    }
}

template <typename T> using const_range_object = ColumnarAttributeRange<T, const_dataset_t>;
template <typename T> using mutable_range_object = ColumnarAttributeRange<T, mutable_dataset_t>;

template <dataset_type_tag dataset_type_> class Dataset {
    struct immutable_t {};
    struct mutable_t {};

  public:
    using dataset_type = dataset_type_;
    using Data = std::conditional_t<is_data_mutable_v<dataset_type>, void, void const>;
    using Indptr = std::conditional_t<is_indptr_mutable_v<dataset_type>, Idx, Idx const>;
    template <class StructType>
    using DataStruct = std::conditional_t<is_data_mutable_v<dataset_type>, StructType, StructType const>;

    // for columnar buffers, Data* data is empty and attributes.data is filled
    // for uniform buffers, indptr is empty
    struct Buffer {
        using Data = Dataset::Data;

        Data* data{nullptr};
        std::vector<AttributeBuffer<Data>> attributes{};
        std::span<Indptr> indptr{};
    };

    template <class StructType> using SpanRange = std::span<StructType>;

    template <class StructType>
    using RangeObject = std::conditional_t<is_data_mutable_v<dataset_type>, mutable_range_object<StructType>,
                                           const_range_object<StructType>>;

    static constexpr Idx invalid_index{-1};

    Dataset(bool is_batch, Idx batch_size, std::string_view dataset_name, MetaData const& meta_data)
        : meta_data_{&meta_data},
          dataset_info_{.is_batch = is_batch,
                        .batch_size = batch_size,
                        .dataset = &meta_data.get_dataset(dataset_name),
                        .component_info = {}} {
        if (dataset_info_.batch_size < 0) {
            throw DatasetError{"Batch size cannot be negative!\n"};
        }
        if (!dataset_info_.is_batch && (dataset_info_.batch_size != 1)) {
            throw DatasetError{"For non-batch dataset, batch size should be one!\n"};
        }
    }

    // implicit conversion constructor from writable to mutable, from writable and mutable to const
    template <dataset_type_tag other_dataset_type>
        requires((is_data_mutable_v<other_dataset_type> && !is_data_mutable_v<dataset_type>) ||
                 (is_indptr_mutable_v<other_dataset_type> && !is_indptr_mutable_v<dataset_type>))
    Dataset(Dataset<other_dataset_type> const& other)
        : meta_data_{&other.meta_data()}, dataset_info_{other.get_description()} {
        for (Idx i{}; i != other.n_components(); ++i) {
            auto const& buffer = other.get_buffer(i);
            Buffer new_buffer{.data = buffer.data, .indptr = buffer.indptr};
            for (auto const& attribute_buffer : buffer.attributes) {

                AttributeBuffer<Data> const new_attribute_buffer{.data = attribute_buffer.data,
                                                                 .meta_attribute = attribute_buffer.meta_attribute};
                new_buffer.attributes.emplace_back(new_attribute_buffer);
            }
            buffers_.push_back(new_buffer);
        }
    }

    MetaData const& meta_data() const { return *meta_data_; }
    bool empty() const { return dataset_info_.component_info.empty(); }
    bool is_batch() const { return dataset_info_.is_batch; }
    Idx batch_size() const { return dataset_info_.batch_size; }
    MetaDataset const& dataset() const { return *dataset_info_.dataset; }
    Idx n_components() const { return static_cast<Idx>(buffers_.size()); }
    DatasetInfo const& get_description() const { return dataset_info_; }
    Buffer const& get_buffer(std::string_view component) const { return get_buffer(find_component(component, true)); }
    Buffer const& get_buffer(Idx i) const { return buffers_[i]; }

    ComponentInfo const& get_component_info(std::string_view component) const {
        return get_component_info(find_component(component, true));
    }
    ComponentInfo const& get_component_info(Idx i) const { return dataset_info_.component_info[i]; }

    constexpr bool is_row_based(std::string_view component) const {
        Idx const idx = find_component(component, false);
        if (idx == invalid_index) {
            return false;
        }
        return is_row_based(idx);
    }
    constexpr bool is_row_based(Idx const i) const { return is_row_based(buffers_[i]); }
    constexpr bool is_row_based(Buffer const& buffer) const { return buffer.data != nullptr; }
    constexpr bool is_columnar(std::string_view component, bool with_attribute_buffers = false) const {
        Idx const idx = find_component(component, false);
        if (idx == invalid_index) {
            return false;
        }
        return is_columnar(idx, with_attribute_buffers);
    }
    constexpr bool is_columnar(Idx const i, bool with_attribute_buffers = false) const {
        return is_columnar(buffers_[i], with_attribute_buffers);
    }
    constexpr bool is_columnar(Buffer const& buffer, bool with_attribute_buffers = false) const {
        return !is_row_based(buffer) && !(with_attribute_buffers && buffer.attributes.empty());
    }

    constexpr bool is_dense(std::string_view component) const {
        Idx const idx = find_component(component, false);
        if (idx == invalid_index) {
            return true; // by definition
        }
        return is_dense(idx);
    }
    constexpr bool is_dense(Idx const i) const { return is_dense(buffers_[i]); }
    constexpr bool is_dense(Buffer const& buffer) const { return buffer.indptr.empty(); }
    constexpr bool is_dense() const {
        return std::ranges::all_of(buffers_, [this](Buffer const& buffer) { return is_dense(buffer); });
    }
    constexpr bool is_sparse(std::string_view component, bool with_attribute_buffers = false) const {
        Idx const idx = find_component(component, false);
        if (idx == invalid_index) {
            return false;
        }
        return is_sparse(idx, with_attribute_buffers);
    }
    constexpr bool is_sparse(Idx const i, bool with_attribute_buffers = false) const {
        return is_sparse(buffers_[i], with_attribute_buffers);
    }
    constexpr bool is_sparse(Buffer const& buffer) const { return !is_dense(buffer); }

    constexpr bool is_uniform(std::string_view component) const {
        Idx const idx = find_component(component, false);
        if (idx == invalid_index) {
            return true; // by definition
        }
        return is_uniform(idx);
    }
    constexpr bool is_uniform(Idx const i) const { return is_uniform(buffers_[i]); }
    constexpr bool is_uniform(Buffer const& buffer) const {
        if (is_dense(buffer)) {
            return true;
        }
        assert(buffer.indptr.size() > 1);
        auto const first_scenario_size = buffer.indptr[1] - buffer.indptr[0];
        return std::ranges::adjacent_find(buffer.indptr, [first_scenario_size](Idx start, Idx stop) {
                   return stop - start != first_scenario_size;
               }) == buffer.indptr.end();
    }

    constexpr Idx uniform_elements_per_scenario(std::string_view component) const {
        Idx const idx = find_component(component, false);
        if (idx == invalid_index) {
            return 0;
        }
        return uniform_elements_per_scenario(idx);
    }
    constexpr Idx uniform_elements_per_scenario(Idx const i) const {
        assert(is_uniform(i));
        if (is_dense(i)) {
            return get_component_info(i).elements_per_scenario;
        }
        auto const& indptr = buffers_[i].indptr;
        assert(indptr.size() > 1);
        return indptr[1] - indptr[0];
    }

    constexpr Idx get_component_scenario_size(std::string_view component, Idx scenario) const {
        return get_component_scenario_size(find_component(component, true), scenario);
    }
    constexpr Idx get_component_scenario_size(Idx component_idx, Idx scenario) const {
        assert(component_idx >= 0 && component_idx < n_components());
        assert(scenario >= 0 && scenario < batch_size());
        auto const& info = get_component_info(component_idx);
        if (info.elements_per_scenario >= 0) {
            return info.elements_per_scenario;
        }
        auto const& indptr = get_buffer(component_idx).indptr;
        return indptr[scenario + 1] - indptr[scenario];
    }

    Idx find_component(std::string_view component, bool required = false) const {
        auto const found = std::ranges::find_if(dataset_info_.component_info, [component](ComponentInfo const& x) {
            return x.component->name == component;
        });
        if (found == dataset_info_.component_info.cend()) {
            if (required) {
                using namespace std::string_literals;
                throw DatasetError{"Cannot find component '"s + std::string{component} + "'!\n"s};
            }
            return invalid_index;
        }
        return std::distance(dataset_info_.component_info.cbegin(), found);
    }
    bool contains_component(std::string_view component) const { return find_component(component) >= 0; }

    void add_component_info(std::string_view component, Idx elements_per_scenario, Idx total_elements)
        requires is_indptr_mutable_v<dataset_type>
    {
        add_component_info_impl(component, elements_per_scenario, total_elements);
    }

    void enable_attribute_indications(std::string_view component)
        requires is_indptr_mutable_v<dataset_type>
    {
        Idx const idx = find_component(component, true);
        dataset_info_.component_info[idx].has_attribute_indications = true;
    }

    void set_attribute_indications(std::string_view component, std::span<MetaAttribute const*> attribute_indications)
        requires is_indptr_mutable_v<dataset_type>
    {
        Idx const idx = find_component(component, true);
        dataset_info_.component_info[idx].attribute_indications = {attribute_indications.begin(),
                                                                   attribute_indications.end()};
    }

    void add_buffer(std::string_view component, std::integral auto elements_per_scenario_,
                    std::integral auto total_elements_, Indptr* indptr, Data* data)
        requires(!is_indptr_mutable_v<dataset_type>)
    {
        auto const elements_per_scenario = static_cast<Idx>(elements_per_scenario_);
        auto const total_elements = static_cast<Idx>(total_elements_);
        check_non_uniform_integrity<immutable_t>(elements_per_scenario, total_elements, indptr);
        add_component_info_impl(component, elements_per_scenario, total_elements);
        buffers_.back().data = data;
        if (indptr) {
            buffers_.back().indptr = get_indptr_span(indptr);
        } else {
            buffers_.back().indptr = {};
        }
    }

    void set_buffer(std::string_view component, Indptr* indptr, Data* data)
        requires is_indptr_mutable_v<dataset_type>
    {
        Idx const idx = find_component(component, true);
        ComponentInfo const& info = dataset_info_.component_info[idx];
        check_non_uniform_integrity<mutable_t>(info.elements_per_scenario, info.total_elements, indptr);
        buffers_[idx].data = data;
        if (indptr) {
            buffers_[idx].indptr = get_indptr_span(indptr);
        } else {
            buffers_[idx].indptr = {};
        }
    }

    void add_attribute_buffer(std::string_view component, std::string_view attribute, Data* data)
        requires(!is_indptr_mutable_v<dataset_type>)
    {
        add_attribute_buffer_impl(component, attribute, data);
    }

    /*
    we decided to go with the same behavior between `add_attribute_buffer` and `set_attribute_buffer` (but different
    entrypoints). The behavior of `set_attribute_buffer` therefore differs from the one of `set_buffer`. The reasoning
    is as follows:

    For components:
    - the deserializer tells the user via the dataset info that a certain component is present in the serialized
    data.
    - It is possible to efficiently determine whether that is the case.
    - The user can then only call `set_buffer` for those components that are already present
    For attributes:
    - the deserializer would need to go over the entire dataset to look for components with the map serialization
        representation to determine whether an attribute is present.
    - this is expensive.
    - the deserializer therefore cannot let the user know beforehand which attributes are present.
    - `set_attribute_buffer` therefore should only be called if it has not been set yet.
    - this is the same behavior as `add_attribute_buffer`.
    */
    void set_attribute_buffer(std::string_view component, std::string_view attribute, Data* data)
        requires is_indptr_mutable_v<dataset_type>
    {
        add_attribute_buffer_impl(component, attribute, data);
    }

    // get buffer by component type
    template <class type_getter, class ComponentType,
              class StructType = DataStruct<typename type_getter::template type<ComponentType>>>
    SpanRange<StructType> get_buffer_span(Idx scenario = invalid_index) const {
        assert(scenario < batch_size());

        if (!is_batch() && scenario > 0) {
            throw DatasetError{"Cannot export a single dataset with specified scenario\n"};
        }

        Idx const idx = find_component(ComponentType::name, false);
        return get_buffer_span_impl<StructType>(scenario, idx);
    }

    template <class type_getter, class ComponentType,
              class StructType = DataStruct<typename type_getter::template type<ComponentType>>>
    RangeObject<StructType> get_columnar_buffer_span(Idx scenario = invalid_index) const {
        assert(scenario < batch_size());

        if (!is_batch() && scenario > 0) {
            throw DatasetError{"Cannot export a single dataset with specified scenario\n"};
        }

        Idx const idx = find_component(ComponentType::name, false);
        return get_columnar_buffer_span_impl<StructType>(scenario, idx);
    }

    // get buffer by component type for all non-empty scenarios in vector span
    template <class type_getter, class ComponentType,
              class StructType = DataStruct<typename type_getter::template type<ComponentType>>>
    std::vector<SpanRange<StructType>> get_buffer_span_all_scenarios() const {
        return get_buffer_span_all_scenarios_impl<type_getter, ComponentType, SpanRange>();
    }

    template <class type_getter, class ComponentType,
              class StructType = DataStruct<typename type_getter::template type<ComponentType>>>
    std::vector<RangeObject<StructType>> get_columnar_buffer_span_all_scenarios() const {
        return get_buffer_span_all_scenarios_impl<type_getter, ComponentType, RangeObject>();
    }

    // get individual dataset from batch
    Dataset get_individual_scenario(Idx scenario) const
        requires(!is_indptr_mutable_v<dataset_type>)
    {
        assert(0 <= scenario && scenario < batch_size());

        Dataset result{*this};
        result.dataset_info_.is_batch = false;
        result.dataset_info_.batch_size = 1;
        for (auto&& [buffer, component_info] : std::views::zip(result.buffers_, result.dataset_info_.component_info)) {
            Idx const size = get_component_scenario_size(component_info.component->name, scenario);
            Idx const offset = component_info.elements_per_scenario >= 0 ? size * scenario : buffer.indptr[scenario];
            component_info.total_elements = size;
            component_info.elements_per_scenario = size;
            buffer.indptr = {};
            if (is_columnar(buffer)) {
                buffer.data = nullptr;
                for (auto& attribute_buffer : buffer.attributes) {
                    attribute_buffer.data = attribute_buffer.meta_attribute->advance_ptr(attribute_buffer.data, offset);
                }
            } else {
                buffer.data = component_info.component->advance_ptr(buffer.data, offset);
            }
        }
        return result;
    }

    // get slice dataset from batch
    Dataset get_slice_scenario(Idx begin, Idx end) const
        requires(!is_indptr_mutable_v<dataset_type>)
    {
        assert(begin <= end);
        assert(0 <= begin);
        assert(end <= batch_size());
        assert(is_batch());
        assert(is_dense());

        // empty slice
        if (begin == end) {
            Dataset result{true, 0, dataset_info_.dataset->name, *meta_data_};
            result.add_buffer("node", 0, 0, nullptr, nullptr);
            return result;
        }

        // start with begin
        Dataset result = get_individual_scenario(begin);
        Idx const batch_size = end - begin;
        result.dataset_info_.is_batch = true;
        result.dataset_info_.batch_size = batch_size;
        for (auto& component_info : result.dataset_info_.component_info) {
            Idx const size = component_info.elements_per_scenario * batch_size;
            component_info.total_elements = size;
        }
        return result;
    }

    template <class type_getter, class ComponentType, functor_c Func,
              class StructType = DataStruct<typename type_getter::template type<ComponentType>>>
        requires std::invocable<Func, SpanRange<StructType>> && std::invocable<Func, RangeObject<StructType>>
    auto for_each_component(Func func, Idx scenario = invalid_index) const {
        if (is_columnar(ComponentType::name)) {
            return func(get_columnar_buffer_span<type_getter, ComponentType, StructType>(scenario));
        }
        return func(get_buffer_span<type_getter, ComponentType, StructType>(scenario));
    }

    template <class StructType, functor_c Func>
    auto for_each_component(std::string_view component_name, Func func, Idx scenario = invalid_index) const {
        Idx const idx = find_component(component_name, false);
        if (idx != invalid_index && is_columnar(idx)) {
            return func(get_columnar_buffer_span_impl<DataStruct<StructType>>(scenario, idx));
        }
        return func(get_buffer_span_impl<DataStruct<StructType>>(scenario, idx));
    }

    void set_next_cartesian_product_dimension(Dataset const* next) {
        Dataset const* current = next;
        while (current != nullptr) {
            if (this == current) {
                throw DatasetError{"Cannot create cyclic cartesian product dimension linked list!\n"};
            }
            current = current->get_next_cartesian_product_dimension();
        }
        next_ = next;
    }
    Dataset const* get_next_cartesian_product_dimension() const { return next_; }

  private:
    MetaData const* meta_data_;
    DatasetInfo dataset_info_;
    std::vector<Buffer> buffers_;
    Dataset const* next_{};

    std::span<Indptr> get_indptr_span(Indptr* indptr) const {
        return std::span{indptr, static_cast<size_t>(batch_size() + 1)};
    }

    void check_uniform_integrity(Idx elements_per_scenario, Idx total_elements) {
        if ((elements_per_scenario >= 0) && (elements_per_scenario * batch_size() != total_elements)) {
            throw DatasetError{
                "For a uniform buffer, total_elements should be equal to elements_per_scenario * batch_size!\n"};
        }
    }

    template <typename check_indptr_content>
        requires std::same_as<check_indptr_content, mutable_t> || std::same_as<check_indptr_content, immutable_t>
    void check_non_uniform_integrity(Idx elements_per_scenario, Idx total_elements, Indptr* indptr) {
        if (elements_per_scenario < 0) {
            if (!indptr) {
                throw DatasetError{"For a non-uniform buffer, indptr should be supplied!\n"};
            }
            if constexpr (std::same_as<check_indptr_content, immutable_t>) {
                auto const indptr_span = std::span{indptr, static_cast<size_t>(batch_size() + 1)};
                if (indptr_span.front() != 0 || indptr_span.back() != total_elements) {
                    throw DatasetError{
                        "For a non-uniform buffer, indptr should begin with 0 and end with total_elements!\n"};
                }
                if (std::ranges::adjacent_find(indptr_span, std::greater{}) != indptr_span.end()) {
                    throw DatasetError{"For a non-uniform buffer, indptr should be non-decreasing!\n"};
                }
            }
        } else if (indptr) {
            throw DatasetError{"For a uniform buffer, indptr should be nullptr!\n"};
        }
    }

    void add_component_info_impl(std::string_view component, Idx elements_per_scenario, Idx total_elements) {
        if (find_component(component) >= 0) {
            throw DatasetError{"Cannot have duplicated components!\n"};
        }
        check_uniform_integrity(elements_per_scenario, total_elements);
        dataset_info_.component_info.push_back({.component = &dataset_info_.dataset->get_component(component),
                                                .elements_per_scenario = elements_per_scenario,
                                                .total_elements = total_elements});
        buffers_.push_back(Buffer{});
    }

    void add_attribute_buffer_impl(std::string_view component, std::string_view attribute, Data* data) {
        Idx const idx = find_component(component, true);
        Buffer& buffer = buffers_[idx];
        if (!is_columnar(buffer)) {
            throw DatasetError{"Cannot add attribute buffers to row-based dataset!\n"};
        }
        if (std::ranges::find_if(buffer.attributes, [&attribute](auto const& buffer_attribute) {
                return buffer_attribute.meta_attribute->name == attribute;
            }) != buffer.attributes.end()) {
            throw DatasetError{"Cannot have duplicated attribute buffers!\n"};
        }
        auto const& component_info = dataset_info_.component_info[idx];
        if (component_info.total_elements > 0 && data == nullptr) {
            throw DatasetError{"Attribute buffer data pointer cannot be null for non-empty component!\n"};
        }
        AttributeBuffer<Data> const attribute_buffer{
            .data = data, .meta_attribute = &component_info.component->get_attribute(attribute)};
        buffer.attributes.emplace_back(attribute_buffer);
    }

    template <class RangeType>
    RangeType get_span_impl(RangeType const& total_range, Idx scenario, Buffer const& buffer,
                            ComponentInfo const& info) const {
        if (scenario < 0) {
            return RangeType{std::begin(total_range), std::end(total_range)};
        }
        if (info.elements_per_scenario < 0) {
            return RangeType{std::begin(total_range) + buffer.indptr[scenario],
                             std::begin(total_range) + buffer.indptr[scenario + 1]};
        }
        return RangeType{std::begin(total_range) + info.elements_per_scenario * scenario,
                         std::begin(total_range) + info.elements_per_scenario * (scenario + 1)};
    }

    template <typename StructType, template <typename> typename RangeType>
        requires std::ranges::view<RangeType<StructType>> &&
                 (std::same_as<RangeType<StructType>, SpanRange<StructType>> ||
                  std::same_as<RangeType<StructType>, RangeObject<StructType>>)
    auto get_buffer_view_impl(Idx scenario, Idx component_idx) const {
        using RangeType_ = RangeType<StructType>;

        // return empty span if the component does not exist
        if (component_idx < 0) {
            return RangeType_{};
        }
        // return span based on uniform or non-uniform buffer
        ComponentInfo const& info = dataset_info_.component_info[component_idx];
        Buffer const& buffer = buffers_[component_idx];

        if constexpr (std::same_as<RangeType_, SpanRange<StructType>>) {
            assert(is_row_based(buffer) || info.total_elements == 0);
            auto const ptr = reinterpret_cast<StructType*>(buffer.data);
            return get_span_impl(RangeType_{ptr, ptr + info.total_elements}, scenario, buffer, info);
        } else if constexpr (std::same_as<RangeType_, RangeObject<StructType>>) {
            assert(is_columnar(buffer));
            return get_span_impl(RangeType_{info.total_elements, buffer.attributes}, scenario, buffer, info);
        } else {
            static_assert(false, "only span and RangeObject are supported");
        }
    }

    // get non-empty row buffer
    template <class StructType> SpanRange<StructType> get_buffer_span_impl(Idx scenario, Idx component_idx) const {
        return get_buffer_view_impl<StructType, SpanRange>(scenario, component_idx);
    }

    // get non-empty columnar buffer
    template <class StructType>
    RangeObject<StructType> get_columnar_buffer_span_impl(Idx scenario, Idx component_idx) const {
        return get_buffer_view_impl<StructType, RangeObject>(scenario, component_idx);
    }

    template <class type_getter, class ComponentType, template <typename> typename RangeType,
              typename StructType = DataStruct<typename type_getter::template type<ComponentType>>>
        requires std::ranges::view<RangeType<StructType>>
    std::vector<RangeType<StructType>> get_buffer_span_all_scenarios_impl() const {
        Idx const component_idx = find_component(ComponentType::name, false);
        return IdxRange{batch_size()} | std::views::transform([this, component_idx](Idx scenario) {
                   return get_buffer_view_impl<StructType, RangeType>(scenario, component_idx);
               }) |
               std::ranges::to<std::vector>();
    }
};

// non-owning, type-erased strided view over a single attribute of a component
// works for both row-based and columnar buffers
struct ConstAttributeView {
    MetaAttribute const* meta_attribute{nullptr};
    char const* first{nullptr};
    Idx stride{};
    Idx size{};

    constexpr bool empty() const { return size == 0; }
    constexpr bool has_data() const { return !empty() && first != nullptr; }

    template <typename UnderlyingType> void check_type() const {
        if (meta_attribute != nullptr && meta_attribute->ctype != ctype_v<UnderlyingType>) {
            throw UnreachableHit{"ConstAttributeView::check_type", "Requested type must match the attribute ctype"};
        }
    }

    template <typename UnderlyingType> auto as() const {
        check_type<UnderlyingType>();
        return IdxRange{size} | std::views::transform([first = first, stride = stride](Idx idx) {
                   return *reinterpret_cast<UnderlyingType const*>(first + idx * stride);
               });
    }

    template <typename UnderlyingType> UnderlyingType get_value(std::size_t row) const {
        check_type<UnderlyingType>();
        return get_value_unchecked<UnderlyingType>(row);
    }

    // The caller must check the type once before repeated access.
    template <typename UnderlyingType> UnderlyingType get_value_unchecked(std::size_t row) const {
        assert(has_data());
        assert(row < narrow_cast<std::size_t>(size));
        return *reinterpret_cast<UnderlyingType const*>(first + narrow_cast<Idx>(row) * stride);
    }
};

// empty if the component is absent or a columnar buffer has no buffer for the attribute
// scenario < 0 (default) returns the view over all scenarios
inline ConstAttributeView get_attribute_view(Dataset<const_dataset_t> const& dataset, std::string_view component,
                                             std::string_view attribute,
                                             Idx scenario = Dataset<const_dataset_t>::invalid_index) {
    assert(scenario < dataset.batch_size());
    if (!dataset.is_batch() && scenario > 0) {
        throw DatasetError{"Cannot export a single dataset with specified scenario\n"};
    }

    ConstAttributeView result{};
    if (Idx const component_idx = dataset.find_component(component, false); component_idx >= 0) {
        auto const& info = dataset.get_component_info(component_idx);
        auto const& buffer = dataset.get_buffer(component_idx);
        auto const& meta_attribute = info.component->get_attribute(attribute);
        result.meta_attribute = &meta_attribute;

        if (dataset.is_row_based(buffer)) {
            result.first = static_cast<char const*>(buffer.data) + meta_attribute.offset;
            result.stride = narrow_cast<Idx>(info.component->size);
        } else if (auto const it = std::ranges::find(buffer.attributes, &meta_attribute,
                                                     &AttributeBuffer<void const>::meta_attribute);
                   it != buffer.attributes.end()) {
            result.first = static_cast<char const*>(it->data);
            result.stride = narrow_cast<Idx>(meta_attribute.size);
        }

        // absent optional attributes (first == nullptr) remain an empty view
        if (result.first != nullptr) {
            if (scenario == Dataset<const_dataset_t>::invalid_index) {
                result.size = info.total_elements;
            } else if (info.elements_per_scenario == -1) { // -1 is used for non-uniform components, i.e., indptr-based
                result.first += buffer.indptr[scenario] * result.stride;
                result.size = buffer.indptr[scenario + 1] - buffer.indptr[scenario];
            } else {
                result.first += info.elements_per_scenario * scenario * result.stride;
                result.size = info.elements_per_scenario;
            }
        }
        assert(scenario == Dataset<const_dataset_t>::invalid_index || scenario >= 0);
        assert(scenario == Dataset<const_dataset_t>::invalid_index || info.elements_per_scenario == -1 ||
               info.elements_per_scenario >= 0);
        assert(result.has_data() || result.empty());
    }
    return result;
}

// non-owning view over the ids of a component, for both row-based and columnar buffers
inline auto get_component_ids_view(Dataset<const_dataset_t> const& dataset, std::string_view component,
                                   Idx scenario = Dataset<const_dataset_t>::invalid_index) {
    return get_attribute_view(dataset, component, "id", scenario).as<ID>();
}

} // namespace meta_data

template <dataset_type_tag dataset_type> using Dataset = meta_data::Dataset<dataset_type>;
using ConstDataset = Dataset<const_dataset_t>;
using MutableDataset = Dataset<mutable_dataset_t>;
using WritableDataset = Dataset<writable_dataset_t>;

} // namespace power_grid_model
