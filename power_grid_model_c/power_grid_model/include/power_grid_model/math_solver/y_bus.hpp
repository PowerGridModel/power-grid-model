// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "../calculation_parameters.hpp"
#include "../common/common.hpp"
#include "../common/counting_iterator.hpp"
#include "../common/enum.hpp"
#include "../common/grouped_index_vector.hpp"
#include "../common/three_phase_tensor.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <ranges>
#include <utility>
#include <vector>

namespace power_grid_model {

// hide implementation in inside namespace
namespace math_solver {

using OffDiagIdxMap = std::array<Idx, 2>; // map of ft and tf for branch

using MatrixPos = std::pair<Idx, Idx>;

struct YBusElementMap {
    MatrixPos pos;
    YBusElement element;
};

// append to element vector
inline void append_element_vector(std::vector<YBusElementMap>& vec, Idx first_bus, Idx second_bus,
                                  YBusElementType element_type, Idx idx) {
    // skip for -1
    if (first_bus == -1 || second_bus == -1) {
        return;
    }
    // add
    vec.push_back({.pos = {first_bus, second_bus}, .element = {.element_type = element_type, .idx = idx}});
}

// counting sort element
inline void counting_sort_element(std::vector<YBusElementMap>& vec, Idx n_bus) {
    // temp vec for swapping
    std::vector<YBusElementMap> temp_vec(std::size(vec));
    IdxVector counter(n_bus, 0);

    // sort column first
    for (YBusElementMap const& element : vec) {
        ++counter[element.pos.second];
    }
    for (size_t i = 1, n = counter.size(); i != n; ++i) {
        counter[i] += counter[i - 1];
    }
    for (auto it_element = vec.rbegin(); it_element != vec.rend(); ++it_element) {
        temp_vec[--counter[it_element->pos.second]] = std::move(*it_element);
    }

    // swap vectors to avoid copying
    vec.swap(temp_vec);

    // sort row second
    std::ranges::fill(counter, 0);
    for (YBusElementMap const& element : vec) {
        ++counter[element.pos.first];
    }
    for (size_t i = 1, n = counter.size(); i != n; ++i) {
        counter[i] += counter[i - 1];
    }
    for (auto it_element = vec.rbegin(); it_element != vec.rend(); ++it_element) {
        temp_vec[--counter[it_element->pos.first]] = std::move(*it_element);
    }

    // final swap to get result back in vec
    vec.swap(temp_vec);
}

// y bus structure
struct YBusStructure {
    // csr structure
    IdxVector row_indptr;
    IdxVector col_indices;
    // element of ybus of all components
    std::vector<YBusElement> y_bus_element;
    std::vector<Idx> y_bus_entry_indptr;
    std::vector<MatrixPos> y_bus_pos_in_entries;
    // sequence entry of bus data
    IdxVector bus_entry;
    // LU csr structure for the y bus with sparse fill-ins
    // this is the structure when y bus is LU-factorized
    // it will contain all the elements plus the elements in fill_in from topology
    // fill_in should never contain entries which already exist in y bus
    IdxVector row_indptr_lu;
    IdxVector col_indices_lu;
    // diagonal entry of lu matrices
    IdxVector diag_lu;

    // map index between LU structure and y bus structure
    // for Element i in lu matrix, it is the element map_lu_y_bus[i] in y bus
    // if the element is a fill-in, map_lu_y_bus[i] = -1
    // i.e. data_lu[i] = data_y_bus[map_lu_y_bus[i]]; if map_lu_y_bus[i] != -1
    IdxVector map_lu_y_bus;
    // transpose entry of the sparse matrix
    // length of nnz_lu Idx array.
    // for lu_transpose_entry[i] indicates the position i-th element in transposed lu matrix in CSR form
    // for entry in the diagonal lu_transpose_entry[i] = i
    IdxVector lu_transpose_entry;

    // construct ybus structure
    explicit YBusStructure(MathModelTopology const& topo) {
        Idx const n_bus = topo.n_bus();
        Idx const n_branch = topo.n_branch();
        Idx const n_branch3_core = topo.n_branch3_core();
        auto const n_fill_in = static_cast<Idx>(topo.fill_in.size());
        // allocate element vector
        std::vector<YBusElementMap> vec_map_element;
        Idx const total_number_entries = 4 * n_branch + n_branch3_core + n_bus + 2 * n_fill_in;
        vec_map_element.reserve(total_number_entries);
        // add element
        // off diagonal element list
        std::vector<OffDiagIdxMap> off_diag_map(n_branch + n_fill_in);
        // loop branch
        for (Idx branch = 0; branch != n_branch; ++branch) {
            // ff, ft, tf, tt for branch
            for (IntS i = 0; i != 4; ++i) {
                Idx const bus1 = topo.branch_bus_idx[branch][i / 2]; // 0, 0, 1, 1
                Idx const bus2 = topo.branch_bus_idx[branch][i % 2]; // 0, 1, 0, 1
                append_element_vector(vec_map_element, bus1, bus2, static_cast<YBusElementType>(i), branch);
            }
        }
        for (Idx core = 0; core != n_branch3_core; ++core) {
            Idx const bus = topo.branch3_core_bus_idx[core];
            append_element_vector(vec_map_element, bus, bus, YBusElementType::branch3_core, core);
        }
        // loop shunt
        for (auto const& [bus, shunts] : enumerated_zip_sequence(topo.shunts_per_bus)) {
            for (Idx const shunt : shunts) {
                append_element_vector(vec_map_element, bus, bus, YBusElementType::shunt, shunt);
            }
        }
        for (Idx fill_in = 0; fill_in != n_fill_in; ++fill_in) {
            Idx const bus1 = topo.fill_in[fill_in][0];
            Idx const bus2 = topo.fill_in[fill_in][1];
            // fill both direction
            append_element_vector(vec_map_element, bus1, bus2, YBusElementType::fill_in_ft, fill_in);
            append_element_vector(vec_map_element, bus2, bus1, YBusElementType::fill_in_tf, fill_in);
        }
        // sort element
        counting_sort_element(vec_map_element, n_bus);
        // initialize nnz and row start
        Idx nnz_counter = 0;
        Idx row_start = 0;
        Idx nnz_counter_lu = 0;
        Idx row_start_lu = 0;
        Idx fill_in_counter = 0;
        // allocate arrays
        row_indptr.resize(n_bus + 1);
        row_indptr[0] = 0;
        row_indptr_lu.resize(n_bus + 1);
        row_indptr_lu[0] = 0;
        bus_entry.resize(n_bus);
        diag_lu.resize(n_bus);
        // start entry indptr as zero
        y_bus_entry_indptr.push_back(0);
        // copy all elements in y bus (excluding fill-in)
        for (YBusElementMap const& m : vec_map_element) {
            if (m.element.element_type != YBusElementType::fill_in_ft &&
                m.element.element_type != YBusElementType::fill_in_tf) {
                y_bus_element.push_back(m.element);
            }
        }

        // iterate the whole element include fill-in
        for (auto it_element = vec_map_element.cbegin(); it_element != vec_map_element.cend();
             // incremental happends in the inner loop, not here
        ) {
            MatrixPos const pos = it_element->pos;
            // row and col
            Idx const row = pos.first;
            Idx const col = pos.second;
            // always assign lu col
            col_indices_lu.push_back(col);
            // iterate lu row if needed
            if (row > row_start_lu) {
                row_indptr_lu[++row_start_lu] = nnz_counter_lu;
            }
            // every row should have entries
            // so the row start (after increment once) should be the same as current row
            assert(row_start_lu == row);
            // assign to y bus structure if not fill-in
            if (it_element->element.element_type != YBusElementType::fill_in_ft &&
                it_element->element.element_type != YBusElementType::fill_in_tf) {
                // assign col
                col_indices.push_back(col);
                // map between y bus and lu struct
                map_lu_y_bus.push_back(nnz_counter);
                // iterate row if needed
                if (row > row_start) {
                    row_indptr[++row_start] = nnz_counter;
                }
                // every row should have entries
                // so the row start (after increment once) should be the same as current row
                assert(row_start == row);
                // assign nnz as indices for bus diag entry
                if (row == col) {
                    bus_entry[row] = nnz_counter;
                    diag_lu[row] = nnz_counter_lu;
                }
                // record off diag entry
                if (row != col) {
                    off_diag_map[it_element->element.idx]
                                // minus 1 because ft is 1 and tf is 2, mapped to 0 and 1
                                [static_cast<Idx>(it_element->element.element_type) - 1] = nnz_counter_lu;
                }
                // inner loop of elements in the same position
                for ( // use it_element to start
                    ; // stop when reach end or new position
                    it_element != vec_map_element.cend() && it_element->pos == pos; ++it_element) {
                    // no fill-ins are allowed
                    assert(it_element->element.element_type != YBusElementType::fill_in_ft &&
                           it_element->element.element_type != YBusElementType::fill_in_tf);
                }
                // all entries in the same position are looped, append indptr
                // need to be offset by fill-in
                y_bus_entry_indptr.push_back((it_element - vec_map_element.cbegin()) - fill_in_counter);
                y_bus_pos_in_entries.push_back(pos);
                // iterate linear nnz
                ++nnz_counter;
                ++nnz_counter_lu;
            }
            // process fill-in
            else {
                // fill-in can never be diagonal
                assert(row != col);
                // fill-in can never be the last element (last is diagonal n_bus - 1, n_bus - 1)
                assert(it_element + 1 != vec_map_element.cend());
                // next element can never be the same
                assert((it_element + 1)->pos != pos);
                // record off diag entry
                off_diag_map[it_element->element.idx + n_branch]
                            // minus 1 because ft is 5 and tf is 6, mapped to 0 and 1
                            [static_cast<Idx>(it_element->element.element_type) - 5] = nnz_counter_lu;
                // map between y bus and lu struct
                map_lu_y_bus.push_back(-1);
                // iterate counter
                ++fill_in_counter;
                ++nnz_counter_lu;
                // iterate loop
                ++it_element;
            }
        }
        // last entry for indptr
        row_indptr[++row_start] = nnz_counter;
        row_indptr_lu[++row_start_lu] = nnz_counter_lu;
        // for empty shunt and branch, add artificial one element
        if (topo.n_branch() == 0 && topo.n_branch3_core() == 0 && topo.n_shunt() == 0) {
            assert(n_bus == 1);
            nnz_counter = 1;
            nnz_counter_lu = 1;
            row_indptr = {0, 1};
            col_indices = {0};
            bus_entry = {0};
            lu_transpose_entry = {0};
            y_bus_entry_indptr = {0, 0};
            row_indptr_lu = {0, 1};
            col_indices_lu = {0};
            diag_lu = {0};
            map_lu_y_bus = {0};
        }
        // no empty row is allowed
        assert(row_start == n_bus);
        assert(row_start_lu == n_bus);
        // size of y_bus_entry_indptr is nnz + 1
        assert(std::ssize(y_bus_entry_indptr) == nnz_counter + 1);
        // end of y_bus_entry_indptr is same as size of entry
        assert(y_bus_entry_indptr.back() == std::ssize(y_bus_element));

        lu_transpose_entry = IdxRange{nnz_counter_lu} | std::ranges::to<IdxVector>();

        // fill off-diagonal, loop all the branches
        for (auto const [entry_1, entry_2] : off_diag_map) {
            // for each branch entry tf and ft, they are transpose to each other
            lu_transpose_entry[entry_1] = entry_2;
            lu_transpose_entry[entry_2] = entry_1;
        }
    }
};

// See also "Node Admittance Matrix" in "State Estimation Alliander"
template <symmetry_tag sym> class YBus {
  public:
    using ParamChangedCallback = std::function<void(bool param_changed)>;

  private:
    // Parameter-change callbacks link this Y-bus to the solver(s) that consume its admittance. A single Y-bus may feed
    // multiple solvers (e.g. when neither parameters nor topology changed, or when several solver types are run
    // consecutively). The callbacks are deliberately dropped on copy so a copied Y-bus does not notify another
    // instance's solvers; they are re-established afterwards (see main_core::MathState). Moving transfers them.
    class ParameterChangeSubscribers {
      public:
        ParameterChangeSubscribers() = default;
        ParameterChangeSubscribers(ParameterChangeSubscribers const& /*other*/) {
            // Copy constructor drops the callbacks to avoid notifying solvers of another instance.
        }
        ParameterChangeSubscribers(ParameterChangeSubscribers&& other) noexcept
            : callbacks_{std::move(other.callbacks_)} {}
        ParameterChangeSubscribers& operator=(ParameterChangeSubscribers const& other) {
            if (this != &other) {
                // Copy assignment drops the callbacks to avoid notifying solvers of another instance.
            }
            callbacks_.clear();
            return *this;
        }
        ParameterChangeSubscribers& operator=(ParameterChangeSubscribers&& other) noexcept {
            if (this != &other) {
                callbacks_ = std::move(other.callbacks_);
            }
            return *this;
        };
        ~ParameterChangeSubscribers() { callbacks_.clear(); };

        void add(ParamChangedCallback callback) { callbacks_.push_back(std::move(callback)); }
        void notify(bool param_changed) const {
            for (auto const& callback : callbacks_) {
                callback(param_changed);
            }
        }

      private:
        std::vector<ParamChangedCallback> callbacks_;
    };

  public:
    YBus(MathModelTopology const& topo, MathModelParam<sym> param,
         std::shared_ptr<YBusStructure const> const& y_bus_struct = {})
        : math_topology_{topo} {
        // use existing struct or make new struct
        if (y_bus_struct) {
            y_bus_struct_ = y_bus_struct;
        } else {
            y_bus_struct_ = std::make_shared<YBusStructure const>(math_topology_.get());
        }
        // update values
        update_admittance(std::move(param));
    }

    // getter
    YBusStructure const& y_bus_structure() const {
        assert(y_bus_struct_ != nullptr);
        return *y_bus_struct_;
    }
    Idx size() const { return static_cast<Idx>(bus_entry().size()); }
    Idx nnz() const { return row_indptr().back(); }
    Idx nnz_lu() const { return row_indptr_lu().back(); }
    IdxVector const& row_indptr() const { return y_bus_structure().row_indptr; }
    IdxVector const& col_indices() const { return y_bus_structure().col_indices; }
    IdxVector const& row_indptr_lu() const { return y_bus_structure().row_indptr_lu; }
    IdxVector const& col_indices_lu() const { return y_bus_structure().col_indices_lu; }
    IdxVector const& lu_transpose_entry() const { return y_bus_structure().lu_transpose_entry; }
    std::vector<YBusElement> const& y_bus_element() const { return y_bus_structure().y_bus_element; }
    IdxVector const& y_bus_entry_indptr() const { return y_bus_structure().y_bus_entry_indptr; }
    constexpr MathModelTopology const& math_topology() const { return math_topology_.get(); }
    constexpr MathModelParam<sym> const& math_model_param() const { return math_model_param_; }

    constexpr ComplexTensorVector<sym> const& admittance() const { return admittance_; }
    IdxVector const& bus_entry() const { return y_bus_structure().bus_entry; }
    IdxVector const& lu_diag() const { return y_bus_structure().diag_lu; }
    IdxVector const& map_lu_y_bus() const { return y_bus_structure().map_lu_y_bus; }

    std::shared_ptr<YBusStructure const> shared_y_bus_structure() const {
        assert(y_bus_struct_ != nullptr);
        return y_bus_struct_;
    }

    void update_admittance(MathModelParam<sym> math_model_param) {
        assert(y_bus_struct_ != nullptr);

        // overwrite the old cached parameters
        math_model_param_ = std::move(math_model_param);
        // construct admittance data
        if (std::ssize(admittance_) != nnz()) {
            admittance_ = ComplexTensorVector<sym>(nnz());
        }
        register_admittance_entries();
        update_admittance_entries(IdxRange{nnz()});
    }

    /**
     * @brief Updates the admittance of the y_bus according to what's changed in math_model.
     *
     * @param math_model_param Shared pointer to the constant math_model parameters.
     * @param math_model_param_incrmt Shared pointer to the constant mathematical model parameters .
     */
    void update_admittance_increment(MathModelParamIncrement<sym> const& math_model_param_incrmt) {
        assert(y_bus_struct_ != nullptr);

        assert(std::ssize(math_model_param_incrmt.branch_param) ==
               std::ssize(math_model_param_incrmt.branch_param_to_change));
        assert(std::ssize(math_model_param_incrmt.branch3_core_param) ==
               std::ssize(math_model_param_incrmt.branch3_core_param_to_change));
        assert(std::ssize(math_model_param_incrmt.shunt_param) ==
               std::ssize(math_model_param_incrmt.shunt_param_to_change));
        assert(std::ssize(math_model_param_incrmt.source_param) ==
               std::ssize(math_model_param_incrmt.source_param_to_change));

        assert(std::ranges::all_of(math_model_param_incrmt.branch_param_to_change, [&](Idx idx) {
            return 0 <= idx && idx < std::ssize(math_model_param_.branch_param);
        }));
        assert(std::ranges::all_of(math_model_param_incrmt.branch3_core_param_to_change, [&](Idx idx) {
            return 0 <= idx && idx < std::ssize(math_model_param_.branch3_core_param);
        }));
        assert(std::ranges::all_of(math_model_param_incrmt.shunt_param_to_change, [&](Idx idx) {
            return 0 <= idx && idx < std::ssize(math_model_param_.shunt_param);
        }));
        assert(std::ranges::all_of(math_model_param_incrmt.source_param_to_change, [&](Idx idx) {
            return 0 <= idx && idx < std::ssize(math_model_param_.source_param);
        }));

        for (auto const& [idx_to_change, params] :
             std::views::zip(math_model_param_incrmt.branch_param_to_change, math_model_param_incrmt.branch_param)) {
            math_model_param_.branch_param[idx_to_change] = params;
        }
        for (auto const& [idx_to_change, params] : std::views::zip(math_model_param_incrmt.branch3_core_param_to_change,
                                                                   math_model_param_incrmt.branch3_core_param)) {
            math_model_param_.branch3_core_param[idx_to_change] = params;
        }
        for (auto const& [idx_to_change, params] :
             std::views::zip(math_model_param_incrmt.shunt_param_to_change, math_model_param_incrmt.shunt_param)) {
            math_model_param_.shunt_param[idx_to_change] = params;
        }
        for (auto const& [idx_to_change, params] :
             std::views::zip(math_model_param_incrmt.source_param_to_change, math_model_param_incrmt.source_param)) {
            math_model_param_.source_param[idx_to_change] = params;
        }

        // source admittance is not part of the y_bus admittance entries but is folded into the solver matrix,
        // so a source change must be signalled explicitly (update_admittance_entries only covers branch/shunt)
        if (!std::ranges::empty(math_model_param_incrmt.source_param_to_change)) {
            parameters_changed(true);
        }

        // process and update affected entries
        update_admittance_entries(by_ref(get_affected_admittance_entries(math_model_param_incrmt)));
    }

    template <non_owning_view_c Entries>
        requires std::same_as<std::ranges::range_value_t<Entries>, Idx>
    void update_admittance_entries(Entries y_bus_entries) {
        assert(std::ssize(admittance_) == nnz());

        auto const& y_bus_element = y_bus_struct_->y_bus_element;
        auto const& y_bus_entry_indptr = y_bus_struct_->y_bus_entry_indptr;
        auto const& math_param_shunt = math_model_param_.shunt_param;
        auto const& math_param_branch = math_model_param_.branch_param;
        auto const& math_param_branch3_core = math_model_param_.branch3_core_param;

        if (!std::ranges::empty(y_bus_entries)) {
            parameters_changed(true);
        }

        for (auto const entry : y_bus_entries) {
            // start admittance accumulation with zero
            ComplexTensor<sym> entry_admittance{0.0};
            // loop over all entries of this position
            for (Idx const element : IdxRange{y_bus_entry_indptr[entry], y_bus_entry_indptr[entry + 1]}) {
                auto const& contribution = y_bus_element[element];

                if (contribution.element_type == YBusElementType::shunt) {
                    // shunt
                    entry_admittance += math_param_shunt[contribution.idx];
                } else if (contribution.element_type == YBusElementType::branch3_core) {
                    entry_admittance += math_param_branch3_core[contribution.idx];
                } else {
                    // branch
                    entry_admittance +=
                        math_param_branch[contribution.idx].value[std::to_underlying(contribution.element_type)];
                }
            }
            // assign
            admittance_[entry] = std::move(entry_admittance);
        }
    }

    void register_admittance_entries() {
        y_bus_entries_per_branch_ = std::vector<IdxVector>(std::size(math_model_param_.branch_param));
        y_bus_entries_per_branch3_core_ = std::vector<IdxVector>(std::size(math_model_param_.branch3_core_param));
        y_bus_entries_per_shunt_ = std::vector<IdxVector>(std::size(math_model_param_.shunt_param));

        auto const& y_bus_element = y_bus_struct_->y_bus_element;
        auto const& y_bus_entry_indptr = y_bus_struct_->y_bus_entry_indptr;
        // loop for each y bus position
        for (Idx const entry : IdxRange{nnz()}) {
            for (Idx const element : IdxRange{y_bus_entry_indptr[entry], y_bus_entry_indptr[entry + 1]}) {
                auto const& contribution = y_bus_element[element];

                if (contribution.element_type == YBusElementType::shunt) {
                    // shunt
                    y_bus_entries_per_shunt_[contribution.idx].push_back(entry);
                } else if (contribution.element_type == YBusElementType::branch3_core) {
                    y_bus_entries_per_branch3_core_[contribution.idx].push_back(entry);
                } else {
                    // branch
                    y_bus_entries_per_branch_[contribution.idx].push_back(entry);
                }
            }
        }
    }

    IdxVector get_affected_admittance_entries(MathModelParamIncrement<sym> const& math_model_param_incrmt) const {
        auto affected_by_branch =
            math_model_param_incrmt.branch_param_to_change |
            std::views::transform([this](Idx idx) -> IdxVector const& { return y_bus_entries_per_branch_[idx]; }) |
            std::views::join;
        auto affected_by_branch3_core = math_model_param_incrmt.branch3_core_param_to_change |
                                        std::views::transform([this](Idx idx) -> IdxVector const& {
                                            return y_bus_entries_per_branch3_core_[idx];
                                        }) |
                                        std::views::join;
        auto affected_by_shunt =
            math_model_param_incrmt.shunt_param_to_change |
            std::views::transform([this](Idx idx) -> IdxVector const& { return y_bus_entries_per_shunt_[idx]; }) |
            std::views::join;

        // TODO(mgovers): once C++26 is available, we can use std::views::concat
        IdxVector affected_entries;
        affected_entries.reserve(4 * std::ssize(math_model_param_incrmt.branch_param_to_change) +
                                 std::ssize(math_model_param_incrmt.branch3_core_param_to_change) +
                                 std::ssize(math_model_param_incrmt.shunt_param_to_change));
#if __cpp_lib_containers_ranges >= 202202L
        affected_entries.append_range(std::move(affected_by_branch));
        affected_entries.append_range(std::move(affected_by_branch3_core));
        affected_entries.append_range(std::move(affected_by_shunt));
#else
        std::ranges::copy(std::move(affected_by_branch), std::back_inserter(affected_entries));
        std::ranges::copy(std::move(affected_by_branch3_core), std::back_inserter(affected_entries));
        std::ranges::copy(std::move(affected_by_shunt), std::back_inserter(affected_entries));
#endif
        std::ranges::sort(affected_entries);
        const auto [first, last] = std::ranges::unique(affected_entries);
        affected_entries.erase(first, last);
        return affected_entries;
    }

    ComplexValue<sym> calculate_injection(ComplexValueVector<sym> const& u, Idx bus_number) const {
        Idx const begin = row_indptr()[bus_number];
        Idx const end = row_indptr()[bus_number + 1];
        ComplexValue<sym> const i_inj = std::transform_reduce(
            col_indices().cbegin() + begin, col_indices().cbegin() + end, admittance().cbegin() + begin,
            ComplexValue<sym>{0.0}, std::plus{}, [&u](Idx j, ComplexTensor<sym> const& y) { return dot(y, u[j]); });
        return conj(i_inj) * u[bus_number];
    }

    ComplexValueVector<sym> calculate_injection(ComplexValueVector<sym> const& u) const {
        ComplexValueVector<sym> s(size());
        std::transform(IdxCount{0}, IdxCount{size()}, s.begin(),
                       [this, &u](Idx bus) { return calculate_injection(u, bus); });
        return s;
    }

    // calculate branch flow based on voltage
    template <typename T>
        requires std::same_as<T, BranchSolverOutput<sym>> || std::same_as<T, BranchShortCircuitSolverOutput<sym>>
    std::vector<T> calculate_branch_flow(ComplexValueVector<sym> const& u) const {
        return std::views::zip(math_topology_.get().branch_bus_idx, math_model_param_.branch_param) |
               std::views::transform([&u](auto const& branch_idx_params) -> T {
                   auto const& [branch_idx, param] = branch_idx_params;

                   auto const [f, t] = branch_idx;
                   // if one side is disconnected, use zero voltage at that side
                   ComplexValue<sym> const uf = f != -1 ? u[f] : ComplexValue<sym>{0.0};
                   ComplexValue<sym> const ut = t != -1 ? u[t] : ComplexValue<sym>{0.0};
                   T output;

                   // See "Branch Flow Calculation" in "State Estimation Alliander"
                   output.i_f = dot(param.yff(), uf) + dot(param.yft(), ut);
                   output.i_t = dot(param.ytf(), uf) + dot(param.ytt(), ut);

                   // TODO(mgovers): cleanup v2: branch solver output should always be in current domain; conversion to
                   // power domain should be done in main_core/output.hpp
                   if constexpr (std::same_as<T, BranchSolverOutput<sym>>) {
                       // See "Shunt Injection Flow Calculation" in "State Estimation Alliander"
                       output.s_f = uf * conj(output.i_f);
                       output.s_t = ut * conj(output.i_t);
                   }

                   return output;
               }) |
               std::ranges::to<std::vector<T>>();
    }

    // calculate shunt flow based on voltage, injection direction
    template <typename SolverOutputType>
        requires std::same_as<SolverOutputType, ApplianceSolverOutput<sym>> ||
                 std::same_as<SolverOutputType, ApplianceShortCircuitSolverOutput<sym>>
    std::vector<SolverOutputType> calculate_shunt_flow(ComplexValueVector<sym> const& u) const {
        std::vector<SolverOutputType> shunt_flow(math_topology_.get().n_shunt());
        for (auto const [bus, shunts] : enumerated_zip_sequence(math_topology_.get().shunts_per_bus)) {
            for (Idx const shunt : shunts) {
                // See "Branch/Shunt Power Flow" in "State Estimation Alliander"
                // NOTE: the negative sign for injection direction!
                shunt_flow[shunt].i = -dot(math_model_param_.shunt_param[shunt], u[bus]);

                // TODO(mgovers): cleanup v2: appliance solver output should always be in current domain;
                // conversion to power domain should be done in main_core/output.hpp
                if constexpr (std::same_as<SolverOutputType, ApplianceSolverOutput<sym>>) {
                    // See "Branch/Shunt Power Flow" in "State Estimation Alliander"
                    shunt_flow[shunt].s = u[bus] * conj(shunt_flow[shunt].i);
                }
            }
        }
        return shunt_flow;
    }

    /// @brief add a callback used to signal a parameter change to a solver linked to this Y-bus
    ///
    /// A Y-bus may be linked to more than one solver. The callbacks are not carried over when the Y-bus is copied, so
    /// they must be (re-)established after every copy (see main_core::MathState).
    /// @param callback the callback to invoke on a parameter change
    void add_parameters_changed_callback(ParamChangedCallback callback) {
        parameters_changed_callbacks_.add(std::move(callback));
    }

  private:
    // csr structure
    std::shared_ptr<YBusStructure const> y_bus_struct_;

    // admittance
    ComplexTensorVector<sym> admittance_;

    // cache math topology
    std::reference_wrapper<MathModelTopology const> math_topology_;

    // cache the math parameters
    MathModelParam<sym> math_model_param_;

    std::vector<IdxVector> y_bus_entries_per_branch_;
    std::vector<IdxVector> y_bus_entries_per_branch3_core_;
    std::vector<IdxVector> y_bus_entries_per_shunt_;

    ParameterChangeSubscribers parameters_changed_callbacks_;

    void parameters_changed(bool param_changed) const { parameters_changed_callbacks_.notify(param_changed); }
};

} // namespace math_solver

using math_solver::YBus;

} // namespace power_grid_model
