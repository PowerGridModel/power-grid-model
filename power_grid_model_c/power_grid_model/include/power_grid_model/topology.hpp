// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#ifndef PGM_CXX_MODULE_PURVIEW
#include "common/typing.hpp"
#include "sparse_ordering.hpp"
#endif

#ifndef PGM_CXX_MODULE_PURVIEW
#include "calculation_parameters.hpp"
#include "common/common.hpp"
#include "common/counting_iterator.hpp"
#include "common/enum.hpp"
#include "common/grouped_index_vector.hpp"
#include "index_mapping.hpp"
#endif

#ifndef PGM_CXX_MODULE_PURVIEW
#include <boost/graph/adjacency_list.hpp>
#include <boost/graph/compressed_sparse_row_graph.hpp>
#include <boost/graph/depth_first_search.hpp>
#include <boost/graph/graph_selectors.hpp>
#include <boost/graph/graph_traits.hpp>
#include <boost/graph/iteration_macros.hpp>
#include <boost/graph/properties.hpp>
#include <boost/iterator/counting_iterator.hpp>
#include <boost/pending/property.hpp>
#endif

#ifndef PGM_CXX_MODULE_PURVIEW
#include <algorithm>
#include <array>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <map>
#include <memory>
#include <ranges>
#include <type_traits>
#include <utility>
#include <vector>
#endif

// build topology of the grid
// divide grid into several math models
// start search from a source
// using DFS search

namespace power_grid_model::topology {

class Topology {
    using GraphIdx = size_t;

    struct GlobalEdge {
        double phase_shift;
    };

    struct GlobalVertex {
        boost::default_color_type color;
    };

    // sparse directed graph
    // edge i -> j, the phase shift is node_j - node_i
    // so to move forward from i to j, the phase shift is appended by value at (i, j)
    // for 3-way branch, the internal node is appended at the end one by one
    // n_node + k, k as branch3 sequence number
    // branch3 #0, has internal node idx n_node
    // branch3 #1, has internal node idx n_node + 1
    using GlobalGraph = boost::compressed_sparse_row_graph<boost::directedS, GlobalVertex, GlobalEdge,
                                                           boost::no_property, GraphIdx, GraphIdx>;

    // dfs visitor for global graph
    class GlobalDFSVisitor : public boost::dfs_visitor<> {
      public:
        inline GlobalDFSVisitor(Idx math_group, std::vector<Idx2D>& node_coupling, std::vector<double>& phase_shift,
                         std::vector<Idx>& dfs_node, std::vector<GraphIdx>& predecessors,
                         std::vector<std::pair<GraphIdx, GraphIdx>>& back_edges)
            : math_group_{math_group},
              node_coupling_{node_coupling},
              phase_shift_{phase_shift},
              dfs_node_{dfs_node},
              predecessors_{predecessors},
              back_edges_{back_edges} {}

        // accumulate phase shift
        // assign predecessor
        inline void tree_edge(GlobalGraph::edge_descriptor e, GlobalGraph const& g) {
            GraphIdx const source = boost::source(e, g);
            GraphIdx const target = boost::target(e, g);
            phase_shift_[target] = phase_shift_[source] + g[e].phase_shift;
            predecessors_[target] = source;
        }

        // forward_or_cross_edge
        // in symmetric directed graph (equivalent to undirected)
        //    forward edge is ignored
        //    cross edge does not exist

        // back edge, judge if it forms a cycle
        inline void back_edge(GlobalGraph::edge_descriptor e, GlobalGraph const& g) {
            GraphIdx const source = boost::source(e, g);
            GraphIdx const target = boost::target(e, g);
            // if this edge matches in the current tree as target->source
            // it does not form a cycle, but an anti-parallel edge
            // else it forms a cycle
            if (predecessors_[source] != target) {
                back_edges_.emplace_back(source, target);
            }
        }

        // assign node to math group
        // append node to dfs list
        inline void discover_vertex(GlobalGraph::vertex_descriptor u, GlobalGraph const& /* unused_value */) {
            node_coupling_[u].group = math_group_;
            dfs_node_.push_back(static_cast<Idx>(u));
        }

      private:
        Idx math_group_;

        // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
        std::vector<Idx2D>& node_coupling_;
        std::vector<double>& phase_shift_;
        std::vector<Idx>& dfs_node_;
        std::vector<GraphIdx>& predecessors_;
        std::vector<std::pair<GraphIdx, GraphIdx>>& back_edges_;
        // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
    };

  public:
    inline Topology(ReducedComponentTopology const& comp_topo, ComponentConnections const& comp_conn)
        : comp_topo_{comp_topo},
          comp_conn_{comp_conn},
          phase_shift_(comp_topo_.n_node_total(), 0.0),
          predecessors_(
              boost::counting_iterator<GraphIdx>{0}, // Predecessors is initialized as 0, 1, 2, ..., n_node_total() - 1
              boost::counting_iterator<GraphIdx>{narrow_cast<GraphIdx>(comp_topo_.n_node_total())}),
          node_status_(comp_topo_.n_node_total(), not_processed) {}

    // build topology
    inline std::pair<std::vector<std::shared_ptr<MathModelTopology const>>,
              std::shared_ptr<TopologicalComponentToMathCoupling const>>
    build_topology() {
        reset_topology();
        build_sparse_graph();
        dfs_search();
        couple_branch();
        // Links are not coupled here; they're merged into topological nodes in supernodes.hpp
        couple_all_appliance();
        couple_voltage_regulators();
        couple_sensors();
        // create return pair with shared pointer
        std::pair<std::vector<std::shared_ptr<MathModelTopology const>>,
                  std::shared_ptr<TopologicalComponentToMathCoupling const>>
            pair;
        for (Idx const k : IdxRange{std::ssize(math_topology_)}) {
            pair.first.emplace_back(std::make_shared<MathModelTopology const>(std::move(math_topology_[k])));
        }
        pair.second = std::make_shared<TopologicalComponentToMathCoupling const>(std::move(comp_coup_));
        return pair;
    }

  private:
    // input
    ReducedComponentTopology const& comp_topo_; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members)
    ComponentConnections const& comp_conn_;     // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members)

    // intermediate
    GlobalGraph global_graph_;
    DoubleVector phase_shift_;
    std::vector<GraphIdx> predecessors_;
    // node status
    static constexpr Idx not_processed{-1};                        // assume node in the far end of a tree structure
    static constexpr Idx in_cycle_or_between_source_and_cycle{-2}; // reordering not yet happened
    std::vector<Idx> node_status_; // >=0, temporary internal bus number for minimum degree reordering
    // output
    std::vector<MathModelTopology> math_topology_;
    TopologicalComponentToMathCoupling comp_coup_;

    inline void reset_topology() {
        constexpr auto unknown_idx2d = Idx2D{.group = disconnected, .pos = disconnected};
        constexpr auto unknown_idx2d_branch3 =
            Idx2DBranch3{.group = disconnected, .pos = {disconnected, disconnected, disconnected}};

        comp_coup_.node.resize(comp_topo_.n_node_total(), unknown_idx2d);
        comp_coup_.branch.resize(comp_topo_.branch_node_idx.size(), unknown_idx2d);
        comp_coup_.branch3.resize(comp_topo_.branch3_node_idx.size(), unknown_idx2d_branch3);
        comp_coup_.shunt.resize(comp_topo_.shunt_node_idx.size(), unknown_idx2d);
        comp_coup_.load_gen.resize(comp_topo_.load_gen_node_idx.size(), unknown_idx2d);
        comp_coup_.source.resize(comp_topo_.source_node_idx.size(), unknown_idx2d);
        comp_coup_.voltage_sensor.resize(comp_topo_.voltage_sensor_node_idx.size(), unknown_idx2d);
        comp_coup_.power_sensor.resize(comp_topo_.power_sensor_object_idx.size(), unknown_idx2d);
        comp_coup_.current_sensor.resize(comp_topo_.current_sensor_object_idx.size(), unknown_idx2d);
        comp_coup_.voltage_regulator.resize(comp_topo_.regulated_object_idx.size(), unknown_idx2d);
    }

    template <functor_c F> static inline void for_all_vertices(GlobalGraph const& graph, F func) {
        BGL_FORALL_VERTICES(v, graph, GlobalGraph) { func(v); }
    }

    inline void build_sparse_graph() {
        std::vector<std::pair<GraphIdx, GraphIdx>> edges;
        std::vector<GlobalEdge> edge_props;
        // k as branch number for 2-way branch
        for (auto const& [branch_node_idx, branch_connected, phase_shift] :
             std::views::zip(by_const_ref(comp_topo_.branch_node_idx), comp_conn_.branch_connected,
                             comp_conn_.branch_phase_shift)) {
            auto const [i, j] = branch_node_idx;
            auto const [i_status, j_status] = branch_connected;
            // node_i - node_j
            if (i_status != 0 && j_status != 0 && i != j) {
                // node_j - node_i
                edges.emplace_back(narrow_cast<GraphIdx>(i), narrow_cast<GraphIdx>(j));
                edge_props.push_back({-phase_shift});
                // node_i - node_j
                edges.emplace_back(narrow_cast<GraphIdx>(j), narrow_cast<GraphIdx>(i));
                edge_props.push_back({phase_shift});
            }
        }
        // k as branch number for 3-way branch
        for (auto const& [i, i_status, phase_shift, j_internal] :
             std::views::zip(by_const_ref(comp_topo_.branch3_node_idx), comp_conn_.branch3_connected,
                             comp_conn_.branch3_phase_shift, std::views::iota(comp_topo_.n_node))) {
            // loop 3 way as indices m
            for (Idx m = 0; m != 3; ++m) {
                if (i_status[m] != 0) {
                    // node_internal - node_i
                    edges.emplace_back(narrow_cast<GraphIdx>(i[m]), narrow_cast<GraphIdx>(j_internal));
                    edge_props.push_back({-phase_shift[m]});
                    // node_i - node_internal
                    edges.emplace_back(narrow_cast<GraphIdx>(j_internal), narrow_cast<GraphIdx>(i[m]));
                    edge_props.push_back({phase_shift[m]});
                }
            }
        }
        // build graph
        global_graph_ = GlobalGraph{boost::edges_are_unsorted_multi_pass, edges.cbegin(), edges.cend(),
                                    edge_props.cbegin(), narrow_cast<GraphIdx>(comp_topo_.n_node_total())};
        for_all_vertices(global_graph_, [this](boost::graph_traits<GlobalGraph>::vertex_descriptor const& v) {
            global_graph_[v].color = boost::default_color_type::white_color;
        });
    }

    inline void dfs_search() {
        // m as math solver sequence number
        Idx math_solver_idx = 0;
        // loop all source as k
        for (auto const& [source_connected, source_node] :
             std::views::zip(comp_conn_.source_connected, by_const_ref(comp_topo_.source_node_idx))) {
            // skip disconnected source
            if (source_connected == IntS{0}) {
                continue;
            }
            // if the source node is already part of a graph
            if (comp_coup_.node[source_node].group != disconnected) {
                // skip the source
                continue;
            }
            // temporary vector to store the node in this dfs search
            std::vector<Idx> dfs_node;
            // back edges
            std::vector<std::pair<GraphIdx, GraphIdx>> back_edges;
            // start dfs search
            boost::depth_first_visit(
                global_graph_, narrow_cast<GraphIdx>(source_node),
                GlobalDFSVisitor{math_solver_idx, comp_coup_.node, phase_shift_, dfs_node, predecessors_, back_edges},
                boost::get(&GlobalVertex::color, global_graph_));

            // begin to construct math topology
            MathModelTopology math_topo_single{};
            // reorder node number
            if (back_edges.empty()) {
                // no cycle, the graph is pure tree structure
                // just reverse the node
                std::ranges::reverse(dfs_node);
                math_topo_single.is_radial = true;
            } else {
                // with cycles, meshed graph
                // use minimum degree
                math_topo_single.fill_in = reorder_node(dfs_node, back_edges);
                math_topo_single.is_radial = false;
            }
            // initialize phase shift
            math_topo_single.phase_shift.resize(dfs_node.size());
            // i as bus number
            Idx i = 0;
            for (auto it = dfs_node.cbegin(); it != dfs_node.cend(); ++it, ++i) {
                Idx const current_node = *it;
                // assign node coupling
                comp_coup_.node[current_node].pos = i;
                // assign phase shift
                math_topo_single.phase_shift[i] = phase_shift_[current_node];
                assert(comp_coup_.node[current_node].group == math_solver_idx);
            }
            assert(i == math_topo_single.n_bus());
            // assign slack bus as the source node
            math_topo_single.slack_bus = comp_coup_.node[source_node].pos;
            math_topology_.emplace_back(std::move(math_topo_single));
            // iterate math model sequence number
            ++math_solver_idx;
            assert(math_solver_idx == std::ssize(math_topology_));
        }
    }

    // re-order dfs_node using minimum degree
    // return list of fill-ins when factorize the matrix
    inline std::vector<BranchIdx> reorder_node(std::vector<Idx>& dfs_node,
                                        std::vector<std::pair<GraphIdx, GraphIdx>> const& back_edges) {
        std::vector<BranchIdx> fill_in;
        // make a copy and clear current vector
        std::vector<Idx> const dfs_node_copy(dfs_node);
        dfs_node.clear();

        // loop all back edges assign all nodes before the back edges as inside cycle
        for (auto const& back_edge : back_edges) {
            GraphIdx node_in_cycle = back_edge.first;

            // loop back from source in the predecessor tree
            // stop if it is already marked as in cycle
            while (node_status_[node_in_cycle] != in_cycle_or_between_source_and_cycle) {
                // assign cycle status and go to predecessor
                node_status_[node_in_cycle] = in_cycle_or_between_source_and_cycle;
                node_in_cycle = predecessors_[node_in_cycle];
            }
        }

        // copy all the far-end non-cyclic node, in reverse order
        std::ranges::copy_if(std::views::reverse(dfs_node_copy), std::back_inserter(dfs_node),
                             [this](Idx x) { return node_status_[x] == not_processed; });

        // copy all cyclic node
        std::vector<Idx> cyclic_node;
        std::ranges::copy_if(dfs_node_copy, std::back_inserter(cyclic_node),
                             [this](Idx x) { return node_status_[x] == in_cycle_or_between_source_and_cycle; });

        // reorder does not make sense if number of cyclic nodes in a sub graph is smaller than 4
        if (cyclic_node.size() < 4) {
            std::ranges::copy(std::views::reverse(cyclic_node), std::back_inserter(dfs_node));
            return fill_in;
        }

        std::map<Idx, std::vector<Idx>> unique_nearest_neighbours;
        for (Idx const node_idx : cyclic_node) {
            auto predecessor = static_cast<Idx>(predecessors_[node_idx]);
            if (predecessor != node_idx) {
                unique_nearest_neighbours[node_idx] = {predecessor};
            }
        }
        for (auto const& [from_node, to_node] : back_edges) {
            auto const from{static_cast<Idx>(from_node)};
            auto const to{static_cast<Idx>(to_node)};
            if (!detail::in_graph(std::pair{from, to}, unique_nearest_neighbours)) {
                unique_nearest_neighbours[from].push_back(to);
            }
        }

        auto [reordered, fills] = minimum_degree_ordering(std::move(unique_nearest_neighbours));

        const auto n_non_cyclic_nodes = static_cast<Idx>(dfs_node.size());
        std::map<Idx, Idx> permuted_node_indices;
        for (Idx const idx : IdxRange{std::ssize(reordered)}) {
            permuted_node_indices[reordered[idx]] = n_non_cyclic_nodes + idx;
        }

        dfs_node.insert(dfs_node.end(), reordered.begin(), reordered.end());
        for (auto [from, to] : fills) {
            auto from_reordered = permuted_node_indices[from];
            auto to_reordered = permuted_node_indices[to];
            fill_in.push_back({from_reordered, to_reordered});
        }

        return fill_in;
    }

    inline void couple_branch() {
        auto const get_group_pos_if = []([[maybe_unused]] Idx math_group, IntS status, Idx2D const& math_idx) {
            if (status == 0) {
                return disconnected;
            }
            assert(math_group == math_idx.group);
            return math_idx.pos;
        };
        // k as branch number for 2-way branch
        for (auto&& [idx, branch_node_idx, branch_connected] :
             std::views::zip(std::views::iota(0), by_const_ref(comp_topo_.branch_node_idx),
                             std::as_const(comp_conn_.branch_connected))) {
            assert( // NOSONAR(R354) // NOLINT(cert-dcl03-c,hicpp-static-assert,misc-static-assert)
                std::ssize(branch_connected) == 2);

            auto const [i, j] = branch_node_idx;
            IntS const i_status = branch_connected[0];
            IntS const j_status = branch_connected[1];
            Idx2D const i_math = comp_coup_.node[i];
            Idx2D const j_math = comp_coup_.node[j];
            Idx const math_group = [&]() {
                if (i_status != 0 && i_math.group != disconnected) {
                    return i_math.group;
                }
                if (j_status != 0 && j_math.group != disconnected) {
                    return j_math.group;
                }
                return disconnected;
            }();
            // skip if no math model connected
            if (math_group == disconnected) {
                continue;
            }
            assert(i_status || j_status);
            // get and set branch idx in math model
            BranchIdx const branch_idx{get_group_pos_if(math_group, i_status, i_math),
                                       get_group_pos_if(math_group, j_status, j_math)};
            // current branch position index in math model
            auto const branch_pos = math_topology_[math_group].n_branch();
            // push back
            math_topology_[math_group].branch_bus_idx.push_back(branch_idx);
            // set branch idx in coupling
            comp_coup_.branch[idx] = Idx2D{.group = math_group, .pos = branch_pos};
        }
        // k as branch number for 3-way branch
        for (auto&& [idx, i, i_status, j_math] :
             std::views::zip(std::views::iota(0), by_const_ref(comp_topo_.branch3_node_idx),
                             std::as_const(comp_conn_.branch3_connected),
                             std::views::drop(std::as_const(comp_coup_.node), std::as_const(comp_topo_.n_node)))) {
            std::array<Idx2D, 3> const i_math{
                comp_coup_.node[i[0]],
                comp_coup_.node[i[1]],
                comp_coup_.node[i[2]],
            };
            // internal node number as j
            Idx const math_group = [&]() {
                Idx group = disconnected;
                // loop 3 way as indices n
                for (size_t n = 0; n != 3; ++n) {
                    if (i_status[n] != 0 && i_math[n].group != disconnected) {
                        group = i_math[n].group;
                    }
                }
                return group;
            }();
            // skip if no math model connected
            if (math_group == disconnected) {
                assert(j_math.group == disconnected);
                continue;
            }
            assert(i_status[0] || i_status[1] || i_status[2]);
            assert(j_math.group == math_group);
            // branch3
            // TODO make this const
            Idx2DBranch3 idx_branch3{};
            idx_branch3.group = math_group;
            // loop 3 way as indices n
            for (size_t n = 0; n != 3; ++n) {
                // get and set branch idx in math model
                // j side is always connected
                // connect i side if i_status is true
                BranchIdx const branch_idx{get_group_pos_if(math_group, i_status[n], i_math[n]), j_math.pos};
                // current branch position index in math model
                auto const branch_pos = math_topology_[math_group].n_branch();
                // push back
                math_topology_[math_group].branch_bus_idx.push_back(branch_idx);
                // set branch idx in coupling
                idx_branch3.pos[n] = branch_pos;
            }
            // set branch idx in coupling
            comp_coup_.branch3[idx] = idx_branch3;
        }
    }

    // proxy class to find the coupled object in math model in the coupling process to a single type object
    //    given a particular component index
    struct SingleTypeObjectFinder {
        inline Idx size() const { return static_cast<Idx>(component_obj_idx.size()); }
        inline Idx2D find_math_object(Idx component_i) const { return objects_coupling[component_obj_idx[component_i]]; }

        std::span<Idx const> component_obj_idx;
        std::span<Idx2D const> objects_coupling;
    };

    // proxy class to find coupled branch in math model for sensor measured at from side, or at 1/2/3 side of branch3
    // they are all coupled to the from-side of some branches in math model
    // the key is to find relevant coupling, either via branch or branch3
    struct SensorBranchObjectFinder {
        inline Idx size() const { return static_cast<Idx>(sensor_obj_idx.size()); }
        inline Idx2D find_math_object(Idx component_i) const {
            Idx const obj_idx = sensor_obj_idx[component_i];
            switch (sensor_terminal_type[component_i]) {
                using enum MeasuredTerminalType;

            case branch_from:
                return branch_coupling[obj_idx];
            // return relevant branch mapped from branch3
            case branch3_1:
                return {.group = branch3_coupling[obj_idx].group, .pos = branch3_coupling[obj_idx].pos[0]};
            case branch3_2:
                return {.group = branch3_coupling[obj_idx].group, .pos = branch3_coupling[obj_idx].pos[1]};
            case branch3_3:
                return {.group = branch3_coupling[obj_idx].group, .pos = branch3_coupling[obj_idx].pos[2]};
            default:
                assert(false);
                return {};
            }
        }

        std::span<Idx const> sensor_obj_idx;
        std::span<MeasuredTerminalType const> sensor_terminal_type;
        std::span<Idx2D const> branch_coupling;
        std::span<Idx2DBranch3 const> branch3_coupling;
    };

    // Couple one type of components (e.g. appliances or sensors)
    // The indptr in math topology will be modified
    // The coupling element should be pre-allocated in coupling
    // Only connect the component if include(component_i) returns true
    template <typename GetMathTopoComponent, typename ObjectFinder = SingleTypeObjectFinder,
              typename Predicate = IncludeAll>
        requires std::invocable<std::remove_cvref_t<GetMathTopoComponent>, MathModelTopology&> &&
                 grouped_idx_vector_type<
                     std::remove_reference_t<std::invoke_result_t<GetMathTopoComponent, MathModelTopology&>>>
    inline void couple_object_components(std::invocable<MathModelTopology const&> auto n_obj_fn,
                                  GetMathTopoComponent get_component_topo, ObjectFinder object_finder,
                                  std::vector<Idx2D>& coupling, Predicate include = include_all) {
        auto const n_math_topologies(static_cast<Idx>(math_topology_.size()));
        auto const n_components = object_finder.size();
        std::vector<IdxVector> topo_obj_idx(n_math_topologies);
        std::vector<IdxVector> topo_component_idx(n_math_topologies);

        // Collect objects and components per topology
        for (Idx component_i = 0; component_i != n_components; ++component_i) {
            if (!include(component_i)) {
                continue;
            }
            Idx2D const math_idx = object_finder.find_math_object(component_i);
            Idx const topo_idx = math_idx.group;
            if (topo_idx >= 0) { // Consider non-isolated objects only
                topo_obj_idx[topo_idx].push_back(math_idx.pos);
                topo_component_idx[topo_idx].push_back(component_i);
            }
        }

        // Couple components per topology
        for (Idx topo_idx = 0; topo_idx != n_math_topologies; ++topo_idx) {
            auto& math_topo = math_topology_[topo_idx];
            auto& component_topo = get_component_topo(math_topo);

            IdxVector const& obj_idx = topo_obj_idx[topo_idx];
            Idx const n_obj = n_obj_fn(math_topo);

            IdxVector reorder;
            // Reorder to compressed format for each math topology
            if constexpr (std::same_as<decltype(component_topo), DenseGroupedIdxVector&>) {
                auto&& map = build_dense_mapping(obj_idx, n_obj);
                component_topo = {from_dense, std::move(map.indvector), n_obj};
                reorder = std::move(map.reorder);
            } else {
                auto&& map = build_sparse_mapping(obj_idx, n_obj);
                component_topo = {from_sparse, std::move(map.indptr)};
                reorder = std::move(map.reorder);
            }

            // Store component coupling for the current topology
            for (auto const [new_math_comp_i, old_math_comp_i] :
                 std::views::zip(IdxRange(std::ssize(reorder)), reorder)) {
                Idx const topo_comp_i = topo_component_idx[topo_idx][old_math_comp_i];
                coupling[topo_comp_i] = Idx2D{.group = topo_idx, .pos = new_math_comp_i};
            }
        }
    }

    inline void couple_all_appliance() {
        // shunt
        couple_object_components([](MathModelTopology const& t) { return t.n_bus(); },
                                 [](MathModelTopology& math_topo) -> auto& { return math_topo.shunts_per_bus; },
                                 {.component_obj_idx = comp_topo_.shunt_node_idx, .objects_coupling = comp_coup_.node},
                                 comp_coup_.shunt);
        // load_gen
        couple_object_components(
            [](MathModelTopology const& t) { return t.n_bus(); },
            [](MathModelTopology& math_topo) -> auto& { return math_topo.load_gens_per_bus; },
            {.component_obj_idx = comp_topo_.load_gen_node_idx, .objects_coupling = comp_coup_.node},
            comp_coup_.load_gen);

        // set load gen type
        // resize vector
        std::ranges::for_each(math_topology_,
                              [](MathModelTopology& topo) { topo.load_gen_type.resize(topo.n_load_gen()); });
        // assign load type
        for (Idx i = 0, n = static_cast<Idx>(comp_coup_.load_gen.size()); i != n; ++i) {
            Idx2D const idx_math = comp_coup_.load_gen[i];
            if (idx_math.group == disconnected) {
                continue;
            }
            math_topology_[idx_math.group].load_gen_type[idx_math.pos] = comp_topo_.load_gen_type[i];
        }

        // source
        couple_object_components([](MathModelTopology const& t) { return t.n_bus(); },
                                 [](MathModelTopology& math_topo) -> auto& { return math_topo.sources_per_bus; },
                                 {.component_obj_idx = comp_topo_.source_node_idx, .objects_coupling = comp_coup_.node},
                                 comp_coup_.source, [this](Idx i) { return comp_conn_.source_connected[i]; });
    }

    inline void couple_voltage_regulators() {
        couple_object_components(
            [](MathModelTopology const& t) { return t.n_load_gen(); },
            [](MathModelTopology& math_topo) -> auto& { return math_topo.voltage_regulators_per_load_gen; },
            {.component_obj_idx = comp_topo_.regulated_object_idx, .objects_coupling = comp_coup_.load_gen},
            comp_coup_.voltage_regulator,
            [this](Idx i) { return comp_topo_.regulated_object_type[i] == ComponentType::generic_load_gen; });
    }

    inline void couple_sensors() {
        // voltage sensors
        couple_object_components(
            [](MathModelTopology const& t) { return t.n_bus(); },
            [](MathModelTopology& math_topo) -> auto& { return math_topo.voltage_sensors_per_bus; },
            {.component_obj_idx = comp_topo_.voltage_sensor_node_idx, .objects_coupling = comp_coup_.node},
            comp_coup_.voltage_sensor);

        // source power sensors
        couple_object_components(
            [](MathModelTopology const& t) { return t.n_source(); },
            [](MathModelTopology& math_topo) -> auto& { return math_topo.power_sensors_per_source; },
            {.component_obj_idx = comp_topo_.power_sensor_object_idx, .objects_coupling = comp_coup_.source},
            comp_coup_.power_sensor,
            [this](Idx i) { return comp_topo_.power_sensor_terminal_type[i] == MeasuredTerminalType::source; });

        // shunt power sensors
        couple_object_components(
            [](MathModelTopology const& t) { return t.n_shunt(); },
            [](MathModelTopology& math_topo) -> auto& { return math_topo.power_sensors_per_shunt; },
            {.component_obj_idx = comp_topo_.power_sensor_object_idx, .objects_coupling = comp_coup_.shunt},
            comp_coup_.power_sensor,
            [this](Idx i) { return comp_topo_.power_sensor_terminal_type[i] == MeasuredTerminalType::shunt; });

        // load + generator power sensors
        couple_object_components(
            [](MathModelTopology const& t) { return t.n_load_gen(); },
            [](MathModelTopology& math_topo) -> auto& { return math_topo.power_sensors_per_load_gen; },
            {.component_obj_idx = comp_topo_.power_sensor_object_idx, .objects_coupling = comp_coup_.load_gen},
            comp_coup_.power_sensor,
            [this](Idx i) {
                return comp_topo_.power_sensor_terminal_type[i] == MeasuredTerminalType::load ||
                       comp_topo_.power_sensor_terminal_type[i] == MeasuredTerminalType::generator;
            });

        // branch 'from' power sensors
        // include all branch3 sensors
        auto const predicate_from_power_sensor = [this](Idx i) {
            using enum MeasuredTerminalType;

            return comp_topo_.power_sensor_terminal_type[i] == branch_from ||
                   // all branch3 sensors are at from side in the mathemtical model
                   comp_topo_.power_sensor_terminal_type[i] == branch3_1 ||
                   comp_topo_.power_sensor_terminal_type[i] == branch3_2 ||
                   comp_topo_.power_sensor_terminal_type[i] == branch3_3;
        };
        SensorBranchObjectFinder const object_finder_from_power_sensor{
            .sensor_obj_idx = comp_topo_.power_sensor_object_idx,
            .sensor_terminal_type = comp_topo_.power_sensor_terminal_type,
            .branch_coupling = comp_coup_.branch,
            .branch3_coupling = comp_coup_.branch3};

        // branch 'from' power sensors
        couple_object_components(
            [](MathModelTopology const& t) { return t.n_branch(); },
            [](MathModelTopology& math_topo) -> auto& { return math_topo.power_sensors_per_branch_from; },
            object_finder_from_power_sensor, comp_coup_.power_sensor, predicate_from_power_sensor);

        // branch 'to' power sensors
        couple_object_components(
            [](MathModelTopology const& t) { return t.n_branch(); },
            [](MathModelTopology& math_topo) -> auto& { return math_topo.power_sensors_per_branch_to; },
            {.component_obj_idx = comp_topo_.power_sensor_object_idx, .objects_coupling = comp_coup_.branch},
            comp_coup_.power_sensor,
            [this](Idx i) { return comp_topo_.power_sensor_terminal_type[i] == MeasuredTerminalType::branch_to; });

        // node injection power sensors
        couple_object_components(
            [](MathModelTopology const& t) { return t.n_bus(); },
            [](MathModelTopology& math_topo) -> auto& { return math_topo.power_sensors_per_bus; },
            {.component_obj_idx = comp_topo_.power_sensor_object_idx, .objects_coupling = comp_coup_.node},
            comp_coup_.power_sensor,
            [this](Idx i) { return comp_topo_.power_sensor_terminal_type[i] == MeasuredTerminalType::node; });

        // branch 'from' current sensors
        // include all branch3 sensors
        auto const predicate_from_current_sensor = [this](Idx i) {
            using enum MeasuredTerminalType;

            return comp_topo_.current_sensor_terminal_type[i] == branch_from ||
                   // all branch3 sensors are at from side in the mathemtical model
                   comp_topo_.current_sensor_terminal_type[i] == branch3_1 ||
                   comp_topo_.current_sensor_terminal_type[i] == branch3_2 ||
                   comp_topo_.current_sensor_terminal_type[i] == branch3_3;
        };
        SensorBranchObjectFinder const object_finder_from_current_sensor{
            .sensor_obj_idx = comp_topo_.current_sensor_object_idx,
            .sensor_terminal_type = comp_topo_.current_sensor_terminal_type,
            .branch_coupling = comp_coup_.branch,
            .branch3_coupling = comp_coup_.branch3};

        // branch 'from' current sensors
        couple_object_components(
            [](MathModelTopology const& t) { return t.n_branch(); },
            [](MathModelTopology& math_topo) -> auto& { return math_topo.current_sensors_per_branch_from; },
            object_finder_from_current_sensor, comp_coup_.current_sensor, predicate_from_current_sensor);

        // branch 'to' current sensors
        couple_object_components(
            [](MathModelTopology const& t) { return t.n_branch(); },
            [](MathModelTopology& math_topo) -> auto& { return math_topo.current_sensors_per_branch_to; },
            {.component_obj_idx = comp_topo_.current_sensor_object_idx, .objects_coupling = comp_coup_.branch},
            comp_coup_.current_sensor,
            [this](Idx i) { return comp_topo_.current_sensor_terminal_type[i] == MeasuredTerminalType::branch_to; });
    }
};

} // namespace power_grid_model::topology
