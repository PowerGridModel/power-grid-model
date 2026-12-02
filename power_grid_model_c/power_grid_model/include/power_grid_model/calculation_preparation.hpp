// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#ifndef PGM_CXX_MODULE_PURVIEW
#include "all_components.hpp"
#include "calculation_parameters.hpp"
#include "common/common.hpp"
#include "common/counting_iterator.hpp"
#include "common/exception.hpp"
#include "component/component.hpp"
#include "component/load_gen.hpp"
#include "component/source.hpp"
#include "main_core/main_model_type.hpp"
#include "main_core/math_state.hpp"
#include "main_core/topology.hpp"
#include "main_core/y_bus.hpp"
#include "math_solver/math_solver_dispatch.hpp"
#include "supernodes.hpp"
#include "topology.hpp"
#endif

#ifndef PGM_CXX_MODULE_PURVIEW
#include <algorithm>
#include <cassert>
#include <format>
#include <iterator>
#include <memory>
#include <unordered_map>
#include <vector>
#endif

namespace power_grid_model {
struct SolverPreparationContext {
    main_core::MathState math_state;
    MathSolverDispatcher const* math_solver_dispatcher;
};

template <class ModelType>
    requires(main_core::is_main_model_type_v<ModelType>)
class SolversCacheState {
  public:
    using SequenceIdx = ModelType::SequenceIdx;

  private:
    struct YBusParameterCacheValidity {
        bool sym{false};
        bool asym{false};
    };

    enum class SymmetryMode : IntS { symmetric = 0, asymmetric = 1, not_set = na_IntS };

    bool topology_cache_validity{false};
    YBusParameterCacheValidity parameter_cache_validity{};
    SymmetryMode previous_symmetry_mode{SymmetryMode::not_set};
    SequenceIdx changed_components_indices_{};

  public:
    inline SequenceIdx const& changed_components_indices() const { return changed_components_indices_; }
    inline SequenceIdx& changed_components_indices() { return changed_components_indices_; }
    inline void clear_changed_components_indices() {
        std::ranges::for_each(changed_components_indices(), [](auto& comps) { comps.clear(); });
    }

    inline bool is_topology_valid() const { return topology_cache_validity; }
    inline void set_topology_status(bool topology) { topology_cache_validity = topology; }

    template <symmetry_tag sym> inline bool is_parameter_valid() const {
        if constexpr (is_symmetric_v<sym>) {
            return parameter_cache_validity.sym;
        } else {
            return parameter_cache_validity.asym;
        }
    }
    template <symmetry_tag sym> inline void set_parameter_status(bool parameter) {
        if constexpr (is_symmetric_v<sym>) {
            parameter_cache_validity.sym = parameter;
        } else {
            parameter_cache_validity.asym = parameter;
        }
    }

    template <symmetry_tag sym> inline bool is_symmetry_mode_conserved() const {
        if (previous_symmetry_mode == SymmetryMode::not_set) {
            return false; // No previous calculation
        }

        if constexpr (is_symmetric_v<sym>) {
            return previous_symmetry_mode == SymmetryMode::symmetric;
        } else {
            return previous_symmetry_mode == SymmetryMode::asymmetric;
        }
    }
    template <symmetry_tag sym> inline void set_previous_symmetry_mode() {
        if constexpr (is_symmetric_v<sym>) {
            previous_symmetry_mode = SymmetryMode::symmetric;
        } else {
            previous_symmetry_mode = SymmetryMode::asymmetric;
        }
    }

    inline void update(UpdateChange const& changes) {
        // if topology changed, everything is not up to date
        // if only param changed, set param to not up to date
        if (changes.topo || !is_topology_valid()) {
            set_topology_status(false);
            set_parameter_status<symmetric_t>(false);
            set_parameter_status<asymmetric_t>(false);
            return;
        }

        set_topology_status(true);
        if (changes.param) {
            set_parameter_status<symmetric_t>(false);
            set_parameter_status<asymmetric_t>(false);
            return;
        }
        set_parameter_status<symmetric_t>(is_parameter_valid<symmetric_t>());
        set_parameter_status<asymmetric_t>(is_parameter_valid<asymmetric_t>());
    }
};

namespace detail {
template <class ModelType>
inline void reset_solvers(typename ModelType::MainModelState& state, SolverPreparationContext& solver_context,
                          SolversCacheState<ModelType>& solvers_cache_status) {
    solvers_cache_status.set_topology_status(false);
    solvers_cache_status.template set_parameter_status<symmetric_t>(false);
    solvers_cache_status.template set_parameter_status<asymmetric_t>(false);
    main_core::clear(solver_context.math_state);
    state.math_topology.clear();
    state.topo_comp_coup.reset();
    state.comp_coup = {};
}

template <class ModelType>
inline void rebuild_topology(typename ModelType::MainModelState& state, SolverPreparationContext& solver_context,
                             SolversCacheState<ModelType>& solvers_cache_status) {
    using topology::Topology;

    // clear old solvers
    reset_solvers(state, solver_context, solvers_cache_status);
    // TODO(jguo): cleanup v2 node single link registration path
    // Determine the path based on whether link_node_idx is populated (new path) or empty (old path)
    // link_node_idx being non-empty means new path where links are separated (no node injection sensors)
    // link_node_idx being empty means old path where all edges treated as branches (has node injection sensors)
    bool const has_node_injection_sensors = state.comp_topo->link_node_idx.empty() &&
                                            !std::ranges::empty(main_core::get_component_citer<Link>(state.components));
    ComponentConnections const comp_conn =
        main_core::construct_components_connections<ModelType>(state.components, has_node_injection_sensors);

    // re build
    assert((state.comp_topo->link_node_idx.empty() ||
            (std::ranges::none_of(state.comp_topo->power_sensor_terminal_type,
                                  [](auto const& x) { return x == MeasuredTerminalType::node; }) &&
             std::ranges::none_of(state.comp_topo->current_sensor_terminal_type,
                                  [](auto const& x) { return x == MeasuredTerminalType::node; }))) &&
           "either opt-in to v2 behavior (no node injection sensors) or use old v1 behavior (links are treated as "
           "regular branches) but not both");

    state.reduced_topology =
        std::make_shared<ReducedTopology const>(supernodes::reduce_topology(*state.comp_topo, comp_conn));
    Topology topology{state.reduced_topology->reduced_comp_topo, comp_conn};
    std::tie(state.math_topology, state.topo_comp_coup) = topology.build_topology();

    solvers_cache_status.set_topology_status(true);
    solvers_cache_status.template set_parameter_status<symmetric_t>(false);
    solvers_cache_status.template set_parameter_status<asymmetric_t>(false);
}

struct ReferenceVoltageRegulator {
    ID voltage_regulator_id = na_IntID;
    double u_ref = nan;
};

template <class ModelType>
inline void
check_u_ref_per_node(typename ModelType::MainModelState const& state,
                     std::unordered_map<ID, ReferenceVoltageRegulator>& visited_node_to_reference_regulator) {
    for (auto const& voltage_regulator : state.components.template citer<VoltageRegulator>()) {
        if (!voltage_regulator.status()) {
            continue;
        }

        ID const node_id =
            main_core::get_component<GenericLoadGen>(state.components, voltage_regulator.regulated_object()).node();
        double const u_ref = voltage_regulator.u_ref();

        if (visited_node_to_reference_regulator.contains(node_id)) {
            auto& reference_voltage_regulator = visited_node_to_reference_regulator[node_id];
            if (reference_voltage_regulator.u_ref != u_ref) {
                throw ConflictingVoltageRegulatorURef{
                    std::format("{}, {}", reference_voltage_regulator.voltage_regulator_id, voltage_regulator.id())};
            }
        } else {
            visited_node_to_reference_regulator[node_id] = {.voltage_regulator_id = voltage_regulator.id(),
                                                            .u_ref = u_ref};
        }
    }
}

template <class ModelType>
inline void check_load_gen_typefor_voltage_regulator(typename ModelType::MainModelState const& state) {
    for (auto const& voltage_regulator : state.components.template citer<VoltageRegulator>()) {
        if (!voltage_regulator.status()) {
            continue;
        }

        auto const& load_gen_type =
            main_core::get_component<GenericLoadGen>(state.components, voltage_regulator.regulated_object()).type();
        if (load_gen_type != LoadGenType::const_pq) {
            throw UnsupportedLoadGenTypeForVoltageRegulator{std::format("{}", voltage_regulator.id())};
        }
    }
}

template <class ModelType>
inline void check_sources_and_voltage_regulators(
    typename ModelType::MainModelState const& state,
    std::unordered_map<ID, ReferenceVoltageRegulator> const& visited_node_to_reference_regulator) {
    for (auto const& source : state.components.template citer<Source>()) {
        ID const source_node_id = source.node();
        // only checked against nodes with a voltage regulator that is enabled
        if (source.status() && visited_node_to_reference_regulator.contains(source_node_id)) {
            throw UnsupportedVoltageRegulatorSourceCombinationError{source_node_id};
        }
    }
}

// TODO(figueroa1395): Unit test this function
template <class ModelType> inline void check_state_validity(typename ModelType::MainModelState const& state) {
    if (state.components.template size<VoltageRegulator>() > 0) {
        if (state.components.template size<TransformerTapRegulator>() > 0) {
            throw UnsupportedRegulatorCombinationError{};
        }

        std::unordered_map<ID, ReferenceVoltageRegulator> visited_node_to_reference_regulator;

        check_u_ref_per_node<ModelType>(state, visited_node_to_reference_regulator);

        check_load_gen_typefor_voltage_regulator<ModelType>(state);

        check_sources_and_voltage_regulators<ModelType>(state, visited_node_to_reference_regulator);
    }
}
} // namespace detail

template <class ModelType> inline Idx get_n_math_solvers(typename ModelType::MainModelState const& state) {
    return static_cast<Idx>(state.math_topology.size());
}

template <symmetry_tag sym, class ModelType>
inline void prepare_solvers(typename ModelType::MainModelState& state, SolverPreparationContext& solver_context,
                            SolversCacheState<ModelType>& solvers_cache_status) {
    std::vector<MathSolverProxy<sym>>& solvers = main_core::get_solvers<sym>(solver_context.math_state);
    // rebuild topology if needed
    if (!solvers_cache_status.is_topology_valid()) {
        detail::rebuild_topology(state, solver_context, solvers_cache_status);
    }
    Idx const n_math_solvers = get_n_math_solvers<ModelType>(state);
    main_core::prepare_y_bus<sym, ModelType>(state, n_math_solvers, solver_context.math_state);
    if (n_math_solvers != std::ssize(solvers)) {
        assert(solvers.empty());
        assert(n_math_solvers == std::ssize(main_core::get_y_bus<sym>(solver_context.math_state)));

        solvers.clear();
        solvers.reserve(n_math_solvers);
        std::ranges::transform(state.math_topology, std::back_inserter(solvers),
                               [&solver_context](auto const& math_topo) {
                                   return MathSolverProxy<sym>{solver_context.math_solver_dispatcher, math_topo};
                               });
        main_core::MathState::link_solvers<sym>(main_core::get_y_bus<sym>(solver_context.math_state), solvers);
    } else if (!solvers_cache_status.template is_parameter_valid<sym>()) {
        if (solvers_cache_status.template is_symmetry_mode_conserved<sym>()) {
            main_core::update_y_bus(solver_context.math_state,
                                    main_core::get_math_param_increment<sym, ModelType>(
                                        state, n_math_solvers, solvers_cache_status.changed_components_indices()));
        } else {
            main_core::update_y_bus(solver_context.math_state, main_core::get_math_param<sym>(state, n_math_solvers));
        }
    }
    // else do nothing, set everything up to date
    solvers_cache_status.template set_parameter_status<sym>(true);
    solvers_cache_status.clear_changed_components_indices();
    solvers_cache_status.template set_previous_symmetry_mode<sym>();

    // validate state
    detail::check_state_validity<ModelType>(state);
}
} // namespace power_grid_model
