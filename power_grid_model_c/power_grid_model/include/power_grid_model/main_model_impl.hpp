// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

// main model class

// main include
#include "calculation_parameters.hpp"
#include "calculation_preparation.hpp"
#include "main_model_fwd.hpp"
#include "math_solver/y_bus.hpp"

// common
#include "common/common.hpp"
#include "common/enum.hpp"
#include "common/exception.hpp"
#include "common/logging.hpp"
#include "common/three_phase_tensor.hpp"
#include "common/timer.hpp"

// component include
#include "auxiliary/dataset.hpp"
#include "auxiliary/meta_data.hpp"
#include "auxiliary/update.hpp"
#include "component/component.hpp"

// math model include
#include "math_solver/math_solver_dispatch.hpp"

#include "optimizer/optimizer.hpp"

// main model implementation
#include "calculation.hpp"
#include "main_core/core_utils.hpp"
#include "main_core/input.hpp"
#include "main_core/main_model_type.hpp"
#include "main_core/output.hpp"
#include "main_core/state_queries.hpp"
#include "main_core/topological_node_output.hpp"
#include "main_core/topology.hpp"
#include "main_core/update.hpp"
#include "main_core/warm_start.hpp"

// stl library
#include <algorithm>
#include <array>
#include <cassert>
#include <concepts>
#include <limits>
#include <memory>
#include <ranges>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace power_grid_model {
// solver output type to output type getter meta function
template <solver_output_type SolverOutputType> struct output_type_getter;
template <short_circuit_solver_output_type SolverOutputType> struct output_type_getter<SolverOutputType> {
    using type = meta_data::sc_output_getter_s;
};
template <> struct output_type_getter<SolverOutput<symmetric_t>> {
    using type = meta_data::sym_output_getter_s;
};
template <> struct output_type_getter<SolverOutput<asymmetric_t>> {
    using type = meta_data::asym_output_getter_s;
};

template <class ModelType>
    requires(main_core::is_main_model_type_v<ModelType>)
class MainModelImpl {

  private:
    // internal type traits
    using MainModelState = ModelType::MainModelState;

    using SequenceIdx = ModelType::SequenceIdx;
    using SequenceIdxRefWrappers = ModelType::SequenceIdxRefWrappers;
    using SequenceIdxView = ModelType::SequenceIdxView;
    using OwnedUpdateDataset = ModelType::OwnedUpdateDataset;
    using ComponentFlags = ModelType::ComponentFlags;

  public:
    using ImplType = ModelType;
    using Options = MainModelOptions;
    using MetaData = meta_data::MetaData;

    // constructor with data
    explicit MainModelImpl(double system_frequency, ConstDataset const& input_data,
                           SolverPreparationContext solver_preparation_context, Idx pos = 0)
        : system_frequency_{system_frequency},
          meta_data_{&input_data.meta_data()},
          solver_preparation_context_{std::move(solver_preparation_context)} {
        assert(input_data.get_description().dataset->name == std::string_view("input"));
        add_components(input_data, pos);
        set_construction_complete();
    }

    // constructor with only frequency
    explicit MainModelImpl(double system_frequency, meta_data::MetaData const& meta_data,
                           SolverPreparationContext solver_preparation_context)
        : system_frequency_{system_frequency},
          meta_data_{&meta_data},
          solver_preparation_context_{std::move(solver_preparation_context)} {}

    // helper function to get what components are present in the update data
    ComponentFlags get_components_to_update(ConstDataset const& update_data) const {
        return ModelType::run_functor_with_all_component_types_return_array([&update_data]<typename CompType>() {
            return (update_data.find_component(CompType::name, false) != main_core::utils::invalid_index);
        });
    }

  private:
    // template to construct components
    // using forward interators
    // different selection based on component type
    template <std::derived_from<Base> CompType, non_owning_view_c Inputs> void add_component(Inputs components) {
        assert(!construction_complete_);
        main_core::add_component<CompType>(state_.components, components, system_frequency_);
    }

    void add_components(ConstDataset const& input_data, Idx pos = 0) {
        auto const add_func = [this, pos, &input_data]<typename CT>() {
            input_data.for_each_component<meta_data::input_getter_s, CT>(
                [this](auto const& span) { this->add_component<CT>(span); }, pos);
        };
        ModelType::run_functor_with_all_component_types_return_void(add_func);
    }

    // template to update components
    // using forward interators
    // different selection based on component type
    // if sequence_idx is given, it will be used to load the object instead of using IDs via hash map.
    template <class CompType, cache_type_c CacheType, non_owning_view_c Updates>
    void update_component(Updates updates, std::span<Idx2D const> sequence_idx, bool is_restore = false) {
        constexpr auto comp_index = ModelType::template index_of_component<CompType>;

        assert(construction_complete_);
        assert(std::ranges::ssize(sequence_idx) == std::ranges::ssize(updates));

        if constexpr (CacheType::value) {
            main_core::update::update_inverse<CompType>(
                state_.components, updates, std::back_inserter(std::get<comp_index>(cached_inverse_update_)),
                sequence_idx);
        }

        UpdateChange const changed = main_core::update::update_component<CompType>(
            state_.components, updates,
            std::back_inserter(std::get<comp_index>(solvers_cache_status_.changed_components_indices())), sequence_idx,
            is_restore);

        // update, get changed variable
        solvers_cache_status_.update(changed);
        if constexpr (CacheType::value) {
            cached_state_changes_ = cached_state_changes_ || changed;
        }
    }

    // entry point overload to update one row or column based component type
    template <class CompType, cache_type_c CacheType>
    void update_component_row_col(ConstDataset const& update_data, Idx pos, std::span<Idx2D const> sequence_idx) {
        assert(construction_complete_);
        assert(update_data.get_description().dataset->name == std::string_view("update"));

        update_data.for_each_component<meta_data::update_getter_s, CompType>(
            [this, sequence_idx](auto const& span) { this->update_component<CompType, CacheType>(span, sequence_idx); },
            pos);
    }

  public:
    // overload to update all components across all scenarios
    template <cache_type_c CacheType, typename SequenceIdxMap>
        requires(std::same_as<SequenceIdxMap, SequenceIdx> || std::same_as<SequenceIdxMap, SequenceIdxView>)
    void update_components(ConstDataset const& update_data, Idx pos, SequenceIdxMap const& sequence_idx_map) {
        ModelType::run_functor_with_all_component_types_return_void(
            [this, pos, &update_data, &sequence_idx_map]<typename CT>() {
                this->update_component_row_col<CT, CacheType>(
                    update_data, pos, std::get<ModelType::template index_of_component<CT>>(sequence_idx_map));
            });
    }

    // overload to update all components in the first scenario (e.g. permanent update)
    template <cache_type_c CacheType> void update_components(ConstDataset const& update_data) {
        auto const components_to_update = get_components_to_update(update_data);
        auto const update_independence =
            main_core::update::independence::check_update_independence<ModelType>(state_.components, update_data);
        auto const sequence_idx_map = main_core::update::get_all_sequence_idx_map<ModelType>(
            state_.components, update_data, 0, components_to_update, update_independence, false);
        update_components<CacheType>(update_data, 0, sequence_idx_map);
    }

  private:
    // set complete construction
    // initialize internal arrays
    void set_construction_complete() {
        assert(!construction_complete_);
#ifndef NDEBUG
        // set construction_complete for debug assertions
        construction_complete_ = true;
#endif // !NDEBUG
        state_.components.set_construction_complete();
        // TODO(jguo): cleanup v2 node single link registration path
        has_node_injection_sensors_ = detect_node_injection_sensors();
        state_.comp_topo = std::make_shared<ComponentTopology const>(
            main_core::construct_topology<ModelType>(state_.components, has_node_injection_sensors_));
    }

    bool detect_node_injection_sensors() const {
        return std::ranges::any_of(
            state_.components.template citer<GenericPowerSensor>(),
            [](GenericPowerSensor const& sensor) { return sensor.get_terminal_type() == MeasuredTerminalType::node; });
    }

  public:
    /*
    the the sequence indexer given an input array of ID's for a given component type
    */
    void get_indexer(std::string_view component_type, ID const* id_begin, Idx size, Idx* indexer_begin) const {
        auto const get_index_func = [&components = this->state_.components, component_type, id_begin, size,
                                     indexer_begin]<typename CT>() {
            if (component_type == CT::name) {
                std::transform(id_begin, id_begin + size, indexer_begin, [&components](ID id) {
                    return main_core::get_component_idx_by_id<CT>(components, id).pos;
                });
            }
        };
        ModelType::run_functor_with_all_component_types_return_void(get_index_func);
    }

  private:
    // Entry point for main_model.hpp
    SequenceIdx get_all_sequence_idx_map(ConstDataset const& update_data) {
        auto const components_to_update = get_components_to_update(update_data);
        auto const update_independence =
            main_core::update::independence::check_update_independence<ModelType>(state_.components, update_data);
        return main_core::update::get_all_sequence_idx_map<ModelType>(state_.components, update_data, 0,
                                                                      components_to_update, update_independence, false);
    }

    template <typename CompType> void restore_component(SequenceIdxView const& sequence_idx) {
        constexpr auto component_index = ModelType::template index_of_component<CompType>;

        auto& cached_inverse_update = std::get<component_index>(cached_inverse_update_);
        auto const& component_sequence = std::get<component_index>(sequence_idx);

        if (!cached_inverse_update.empty()) {
            update_component<CompType, permanent_update_t>(by_ref(cached_inverse_update), component_sequence, true);
            cached_inverse_update.clear();
        }
    }

  public:
    // restore the initial values of all components
    void restore_components(SequenceIdxView const& sequence_idx) {
        ModelType::run_functor_with_all_component_types_return_void(
            [this, &sequence_idx]<typename CompType>() { this->restore_component<CompType>(sequence_idx); });

        solvers_cache_status_.update(cached_state_changes_);
        // we can probably reset topo, solvers and ybus here
        cached_state_changes_ = {};
    }

  private:
    void restore_components(SequenceIdxRefWrappers const& sequence_idx) {
        ModelType::run_functor_with_all_component_types_return_void([this, &sequence_idx]<typename CompType>() {
            this->restore_component<CompType>(std::array{std::span<Idx2D const>{
                std::get<ModelType::template index_of_component<CompType>>(sequence_idx).get()}});
        });
    }

    void restore_components(ModelType::SequenceIdx const& sequence_idx) {
        ModelType::run_functor_with_all_component_types_return_void([this, &sequence_idx]<typename CompType>() {
            this->restore_component<CompType>(std::array{
                std::span<Idx2D const>{std::get<ModelType::template index_of_component<CompType>>(sequence_idx)}});
        });
    }

    template <typename MathSolverType, typename YBus, typename PrepareInputFn, typename SolveFn>
        requires std::invocable<std::remove_cvref_t<PrepareInputFn>, Idx /*n_math_solvers*/> &&
                 std::ranges::range<std::invoke_result_t<PrepareInputFn, Idx /*n_math_solvers*/>> &&
                 std::invocable<std::remove_cvref_t<SolveFn>, MathSolverType&, YBus const&,
                                typename std::invoke_result_t<PrepareInputFn, Idx /*n_math_solvers*/>::const_reference,
                                bool, bool> &&
                 solver_output_type<std::invoke_result_t<
                     SolveFn, MathSolverType&, YBus const&,
                     typename std::invoke_result_t<PrepareInputFn, Idx /*n_math_solvers*/>::const_reference, bool,
                     bool>>
    auto calculate_(PrepareInputFn&& prepare_input, SolveFn&& solve, Logger& logger,
                    ModelStateRequest const& state_request) {
        using InputType = std::invoke_result_t<PrepareInputFn, Idx /*n_math_solvers*/>::const_reference;
        using SolverOutputType = std::invoke_result_t<SolveFn, MathSolverType&, YBus const&, InputType, bool, bool>;
        using sym = decode_symmetry_v<SolverOutputType>;

        assert(construction_complete_);
        // prepare
        auto const& input = [this, &logger, prepare_input_ = std::forward<PrepareInputFn>(prepare_input)] {
            Timer const timer{logger, LogEvent::prepare};
            assert(construction_complete_);
            prepare_solvers<sym>(state_, solver_preparation_context_, solvers_cache_status_);
            assert(solvers_cache_status_.is_topology_valid());
            assert(solvers_cache_status_.template is_parameter_valid<sym>());
            return prepare_input_(get_n_math_solvers<ModelType>(state_));
        }();
        // calculate
        return [this, &logger, &input, &state_request, solve_ = std::forward<SolveFn>(solve)] {
            Timer const timer{logger, LogEvent::math_calculation};
            auto& solvers = main_core::get_solvers<sym>(solver_preparation_context_.math_state);
            auto& y_bus_vec = main_core::get_y_bus<sym>(solver_preparation_context_.math_state);
            std::vector<SolverOutputType> solver_output;
            solver_output.reserve(get_n_math_solvers<ModelType>(state_));
            auto const state_mappings = [&]() -> std::vector<ModelStateGroupMapping> {
                if constexpr (steady_state_solver_output_type<SolverOutputType>) {
                    if (state_request.y_bus || state_request.jacobian || state_request.nodal_state) {
                        return create_model_state_mappings<sym>(y_bus_vec);
                    }
                }
                return {};
            }();

            for (Idx i = 0; i != get_n_math_solvers<ModelType>(state_); ++i) {
                SolverOutputType result =
                    solve_(solvers[i], y_bus_vec[i], input[i], state_request.jacobian, state_request.nodal_state);
                if constexpr (steady_state_solver_output_type<SolverOutputType>) {
                    if (state_request.y_bus || state_request.jacobian || state_request.nodal_state) {
                        auto group_state = std::make_shared<ModelStateGroup>();
                        group_state->mapping = std::move(state_mappings[i]);
                        if (state_request.y_bus) {
                            group_state->y_bus = create_y_bus_state(y_bus_vec[i]);
                        }
                        if (state_request.jacobian) {
                            group_state->jacobians = solvers[i].get().get_jacobians();
                            if (!group_state->jacobians.empty()) {
                                group_state->jacobian_structure = ModelStateJacobianStructure{
                                    .row_indptr_lu = y_bus_vec[i].row_indptr_lu(),
                                    .col_indices_lu = y_bus_vec[i].col_indices_lu(),
                                };
                            }
                        }
                        if (state_request.nodal_state) {
                            group_state->nodal_states = solvers[i].get().get_nodal_states();
                        }
                        result.model_state_group = std::move(group_state);
                    }
                }
                solver_output.emplace_back(std::move(result));
            }
            return solver_output;
        }();
    }

    template <symmetry_tag sym, typename YBusVector>
    std::vector<ModelStateGroupMapping> create_model_state_mappings(YBusVector const& y_bus_vec) const {
        std::vector<ModelStateGroupMapping> mappings;
        std::vector<std::vector<std::vector<std::pair<Idx, ID>>>> user_nodes_per_bus;
        mappings.reserve(y_bus_vec.size());
        user_nodes_per_bus.reserve(y_bus_vec.size());
        for (Idx group = 0; group < static_cast<Idx>(y_bus_vec.size()); ++group) {
            Idx const n_bus = y_bus_vec[group].size();
            mappings.push_back(ModelStateGroupMapping{
                .group = group,
                .n_bus = n_bus,
                .is_symmetric = is_symmetric_v<sym>,
                .bus_user_indptr = IdxVector(static_cast<size_t>(n_bus + 1), 0),
                .bus_user_sequence = {},
                .bus_user_id = {},
                .bus_kind =
                    std::vector<ModelStateBusKind>(static_cast<size_t>(n_bus), ModelStateBusKind::synthetic_branch3),
                .origin_branch3_id = std::vector<ID>(static_cast<size_t>(n_bus), static_cast<ID>(-1)),
            });
            user_nodes_per_bus.emplace_back(static_cast<size_t>(n_bus));
        }
        auto const nodes = state_.components.template citer<Node>();
        for (Idx user_sequence = 0; user_sequence < static_cast<Idx>(std::ranges::size(nodes)); ++user_sequence) {
            Idx2D const math_idx = main_core::get_user_node_math_id(state_, user_sequence);
            if (math_idx.group == main_core::isolated_component) {
                continue;
            }
            user_nodes_per_bus[math_idx.group][math_idx.pos].emplace_back(user_sequence, nodes[user_sequence].id());
            mappings[math_idx.group].bus_kind[math_idx.pos] = ModelStateBusKind::input_node;
        }

        auto const branch3s = state_.components.template citer<Branch3>();
        for (Idx branch3_sequence = 0; branch3_sequence < static_cast<Idx>(std::ranges::size(branch3s));
             ++branch3_sequence) {
            Idx2D const math_idx = main_core::get_math_id<Node>(
                state_, state_.reduced_topology->reduced_comp_topo.n_node + branch3_sequence);
            if (math_idx.group == main_core::isolated_component) {
                continue;
            }
            auto const& user_nodes = user_nodes_per_bus[math_idx.group][math_idx.pos];
            if (user_nodes.empty()) {
                mappings[math_idx.group].origin_branch3_id[math_idx.pos] = branch3s[branch3_sequence].id();
            }
        }

        for (auto& mapping : mappings) {
            auto const& group_user_nodes = user_nodes_per_bus[mapping.group];
            for (Idx bus = 0; bus < mapping.n_bus; ++bus) {
                auto const& user_nodes = group_user_nodes[bus];
                for (auto const& [sequence, id] : user_nodes) {
                    mapping.bus_user_sequence.push_back(sequence);
                    mapping.bus_user_id.push_back(id);
                }
                mapping.bus_user_indptr[bus + 1] = static_cast<Idx>(mapping.bus_user_sequence.size());
            }
        }
        return mappings;
    }

    template <symmetry_tag sym> static ModelStateYBus create_y_bus_state(YBus<sym> const& y_bus) {
        ModelStateYBus state{
            .row_indptr = y_bus.row_indptr(),
            .col_indices = y_bus.col_indices(),
            .admittance_real = {},
            .admittance_imag = {},
        };
        auto const& admittance = y_bus.admittance();
        constexpr Idx block_size = is_symmetric_v<sym> ? 1 : 9;
        state.admittance_real.reserve(static_cast<size_t>(y_bus.nnz() * block_size));
        state.admittance_imag.reserve(static_cast<size_t>(y_bus.nnz() * block_size));
        for (Idx entry = 0; entry < y_bus.nnz(); ++entry) {
            if constexpr (is_symmetric_v<sym>) {
                state.admittance_real.push_back(admittance[entry].real());
                state.admittance_imag.push_back(admittance[entry].imag());
            } else {
                for (Idx row = 0; row < 3; ++row) {
                    for (Idx col = 0; col < 3; ++col) {
                        state.admittance_real.push_back(admittance[entry](row, col).real());
                        state.admittance_imag.push_back(admittance[entry](row, col).imag());
                    }
                }
            }
        }
        return state;
    }

    // Calculate with optimization, e.g., automatic tap changer
    template <calculation_type_tag calculation_type, symmetry_tag sym>
    auto calculate_with_optimizer(Options const& options, bool cache_run, Logger& logger,
                                  ModelStateRequest const& state_request,
                                  PowerFlowWarmStart const* warm_start_in = nullptr) {
        auto const get_calculator = [this, &options, cache_run, &logger, &state_request, warm_start_in] {
            using Calc = Calculator<calculation_type, sym>;

            assert(options.optimizer_type == OptimizerType::no_optimization ||
                   (std::derived_from<calculation_type, power_flow_t>));

            return [this, &mutable_comp_coup = state_.comp_coup, &options, cache_run, &logger, &state_request,
                    warm_start_in](MainModelState const& state, CalculationMethod calculation_method) {
                (void)state; // to avoid unused-lambda-capture when in Release build
                (void)warm_start_in;
                assert(&state == &state_);

                auto preparer = [&] {
                    if constexpr (std::derived_from<calculation_type, power_flow_t>) {
                        return Calc::preparer(state, mutable_comp_coup, options, warm_start_in);
                    } else {
                        return Calc::preparer(state, mutable_comp_coup, options);
                    }
                }();
                return calculate_<MathSolverProxy<sym>, YBus<sym>>(
                    preparer, Calc::solver(calculation_method, options, cache_run, logger), logger, state_request);
            };
        };

        SearchMethod const& search_method = options.optimizer_strategy == OptimizerStrategy::any
                                                ? SearchMethod::linear_search
                                                : SearchMethod::binary_search;

        auto result =
            optimizer::get_optimizer<MainModelState, ConstDataset>(
                options.optimizer_type, options.optimizer_strategy, get_calculator(),
                [this](ConstDataset const& update_data) { this->update_components<permanent_update_t>(update_data); },
                *meta_data_, search_method)
                ->optimize(state_, options.calculation_method);
        if constexpr (std::derived_from<calculation_type, power_flow_t>) {
            if (state_request.y_bus || state_request.jacobian || state_request.nodal_state) {
                ModelStateOutput model_state;
                model_state.y_bus_requested = state_request.y_bus;
                model_state.jacobian_requested = state_request.jacobian;
                model_state.nodal_state_requested = state_request.nodal_state;
                auto const nodes = state_.components.template citer<Node>();
                model_state.input_node_group.reserve(std::ranges::size(nodes));
                model_state.input_node_bus.reserve(std::ranges::size(nodes));
                model_state.input_node_id.reserve(std::ranges::size(nodes));
                for (Idx sequence = 0; sequence < static_cast<Idx>(std::ranges::size(nodes)); ++sequence) {
                    Idx2D const math_idx = main_core::get_user_node_math_id(state_, sequence);
                    model_state.input_node_group.push_back(math_idx.group);
                    model_state.input_node_bus.push_back(math_idx.pos);
                    model_state.input_node_id.push_back(nodes[sequence].id());
                }
                for (auto& solver_output : result.solver_output) {
                    if (solver_output.model_state_group) {
                        model_state.groups.push_back(std::move(*solver_output.model_state_group));
                        solver_output.model_state_group.reset();
                    }
                }
                result.model_state = std::move(model_state);
            }
        }
        return result;
    }

    // Single calculation, propagating the results to result_data
    void calculate(Options options, bool cache_run, MutableDataset const& result_data, Logger& logger,
                   ModelStateRequest const* state_request = nullptr, ModelStateOutput* state_output = nullptr,
                   PowerFlowWarmStart const* warm_start_in = nullptr, PowerFlowWarmStart* warm_start_out = nullptr) {
        assert(construction_complete_);
        ModelStateRequest const no_state_request{};
        ModelStateRequest const& request = state_request != nullptr ? *state_request : no_state_request;

        if (options.calculation_type == CalculationType::short_circuit) {
            auto const faults = state_.components.template citer<Fault>();
            auto const is_three_phase = std::ranges::all_of(
                faults, [](Fault const& fault) { return fault.get_fault_type() == FaultType::three_phase; });
            options.calculation_symmetry =
                is_three_phase ? CalculationSymmetry::symmetric : CalculationSymmetry::asymmetric;
        }

        if (options.calculation_type == CalculationType::power_flow &&
            options.calculation_method != CalculationMethod::newton_raphson &&
            state_.components.template size<VoltageRegulator>() > 0) {
            throw InvalidCalculationMethod{};
        }

        calculation_type_symmetry_func_selector(
            options.calculation_type, options.calculation_symmetry,
            [cache_run]<calculation_type_tag calculation_type, symmetry_tag sym>(
                MainModelImpl& main_model_, Options const& options_, MutableDataset const& result_data_, Logger& logger,
                ModelStateRequest const& state_request_, ModelStateOutput* state_output_,
                PowerFlowWarmStart const* warm_start_in_, PowerFlowWarmStart* warm_start_out_) {
                auto math_output = main_model_.calculate_with_optimizer<calculation_type, sym>(
                    options_, cache_run, logger, state_request_, warm_start_in_);
                if constexpr (std::derived_from<calculation_type, power_flow_t>) {
                    if (!cache_run && warm_start_out_ != nullptr) {
                        std::vector<std::optional<ComplexValue<sym>>> warm_voltage(
                            main_model_.state_.reduced_topology->topo_node_coup.coupling.user_nodes_to_topo_nodes
                                .size());
                        for (Idx node_idx = 0; node_idx < narrow_cast<Idx>(warm_voltage.size()); ++node_idx) {
                            Idx2D const math_idx = main_core::get_user_node_math_id(main_model_.state_, node_idx);
                            if (math_idx.group != main_core::isolated_component) {
                                warm_voltage[node_idx] = math_output.solver_output[math_idx.group].u[math_idx.pos];
                            }
                        }
                        warm_start_out_->voltage = std::move(warm_voltage);
                    }
                }
                main_model_.output_result(math_output, result_data_, logger);
                if (state_output_ != nullptr && math_output.model_state) {
                    *state_output_ = std::move(*math_output.model_state);
                }
            },
            *this, options, result_data, logger, request, state_output, warm_start_in, warm_start_out);
    }

  public:
    static auto calculator(Options const& options, MainModelImpl& model, MutableDataset const& target_data,
                           bool cache_run, Logger& logger, ModelStateRequest const* state_request = nullptr,
                           ModelStateOutput* state_output = nullptr, PowerFlowWarmStart const* warm_start_in = nullptr,
                           PowerFlowWarmStart* warm_start_out = nullptr) {
        auto sub_opt = options; // copy
        sub_opt.err_tol = cache_run ? std::numeric_limits<double>::max() : options.err_tol;
        sub_opt.max_iter = cache_run ? 1 : options.max_iter;
        model.calculate(sub_opt, cache_run, target_data, logger, state_request, state_output, warm_start_in,
                        warm_start_out);
    }

    auto const& state() const {
        assert(construction_complete_);
        return state_;
    }
    auto const& meta_data() const {
        assert(construction_complete_);
        assert(meta_data_ != nullptr);
        return *meta_data_;
    }

    void check_no_experimental_features_used(Options const& options, ConstDataset const* batch_dataset) const {
        bool const is_asymmetric_power_flow = options.calculation_type == CalculationType::power_flow &&
                                              options.calculation_symmetry == CalculationSymmetry::asymmetric;
        bool const uses_previous_scenario = options.calculation_type == CalculationType::power_flow &&
                                            options.batch_initialization == BatchInitialization::previous_scenario &&
                                            batch_dataset != nullptr && !batch_dataset->empty();

        auto const regulator_has_q_limits = [](auto const& regulator) {
            return !is_nan(regulator.q_min()) || !is_nan(regulator.q_max());
        };
        auto const has_valid_value = [](auto const& values) {
            return std::ranges::any_of(values, [](double value) { return !is_nan(value); });
        };

        auto const regulator_update_has_q_limits = [&has_valid_value](auto const& span) {
            return has_valid_value(meta_data::get_attribute_span(span, &VoltageRegulatorUpdate::q_min, "q_min")) ||
                   has_valid_value(meta_data::get_attribute_span(span, &VoltageRegulatorUpdate::q_max, "q_max"));
        };

        bool const state_has_q_limits =
            std::ranges::any_of(state_.components.template citer<VoltageRegulator>(), regulator_has_q_limits);

        bool batch_has_q_limits = false;
        for (auto const* dimension = batch_dataset; dimension != nullptr;
             dimension = dimension->get_next_cartesian_product_dimension()) {
            if (dimension->for_each_component<meta_data::update_getter_s, VoltageRegulator>(
                    regulator_update_has_q_limits)) {
                batch_has_q_limits = true;
                break;
            }
        }

        auto const node_update_has_initial_voltage = [&has_valid_value](auto const& span) {
            return has_valid_value(meta_data::get_attribute_span(span, &NodeUpdate::u_pu, "u_pu")) ||
                   has_valid_value(meta_data::get_attribute_span(span, &NodeUpdate::u_angle, "u_angle"));
        };
        bool batch_has_node_initial_voltage = false;
        for (auto const* dimension = batch_dataset; dimension != nullptr;
             dimension = dimension->get_next_cartesian_product_dimension()) {
            if (dimension->for_each_component<meta_data::update_getter_s, Node>(node_update_has_initial_voltage)) {
                batch_has_node_initial_voltage = true;
                break;
            }
        }

        if (uses_previous_scenario) {
            throw ExperimentalFeature{"Batch initialization from the previous power-flow scenario is an experimental "
                                      "feature"};
        }
        if (batch_has_node_initial_voltage) {
            throw ExperimentalFeature{"Updating node initial voltage in a batch is an experimental feature"};
        }

        if (is_asymmetric_power_flow && (state_has_q_limits || batch_has_q_limits)) {
            throw ExperimentalFeature{
                "Voltage Regulator with Qmin/Qmax limits for asymmetric calculations is an experimental feature"};
        }
    }

    void check_no_future_deprecations(Options const& /*options*/, ConstDataset const* /*batch_dataset*/) const {
        // TODO(mgovers): cleanup v2: remove this function, as power sensor creation itself should always throw after
        // node injection sensors removal
        ModelType::run_functor_with_all_component_types_return_void([this]<typename CT>() {
            // only flow sensors have get_terminal_type() so we can filter on it
            if constexpr (requires(CT c) {
                              { c.get_terminal_type() } -> std::same_as<MeasuredTerminalType>;
                          }) {
                if (std::ranges::any_of(state_.components.template citer<CT>(), [](auto const& sensor) {
                        return sensor.get_terminal_type() == MeasuredTerminalType::node;
                    })) {
                    throw InvalidMeasuredTerminalType{MeasuredTerminalType::node, CT::name};
                }
            }
        });
    }

  private:
    template <solver_output_type SolverOutputType>
    void output_result(MathOutput<std::vector<SolverOutputType>> math_output, MutableDataset const& result_data,
                       Logger& logger) const {
        assert(!result_data.is_batch());

        Timer const t_output{logger, LogEvent::produce_output};

        main_core::solve_topological_nodes(state_, math_output);

        auto const output_func = [this, &math_output, &result_data]<typename CT>() {
            result_data.for_each_component<typename output_type_getter<SolverOutputType>::type, CT>(
                [this, &math_output](auto const& span) {
                    if (std::empty(span)) {
                        return;
                    }
                    main_core::output_result<CT>(state_, math_output, span);
                });
        };

        ModelType::run_functor_with_all_component_types_return_void(output_func);
    }

    double system_frequency_;
    MetaData const* meta_data_;

    MainModelState state_;

    SolverPreparationContext solver_preparation_context_;

    SolversCacheStatus<ImplType> solvers_cache_status_{};

    OwnedUpdateDataset cached_inverse_update_{};
    UpdateChange cached_state_changes_{};
    bool has_node_injection_sensors_{false}; // TODO(jguo): cleanup v2 node single link registration path
#ifndef NDEBUG
    // construction_complete is used for debug assertions only
    bool construction_complete_{false};
#endif // !NDEBUG
};

} // namespace power_grid_model
