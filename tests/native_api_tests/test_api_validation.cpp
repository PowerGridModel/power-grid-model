// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include <power_grid_model_c/basics.h>
#include <power_grid_model_cpp/basics.hpp>
#include <power_grid_model_cpp/dataset.hpp>
#include <power_grid_model_cpp/errors.hpp>
#include <power_grid_model_cpp/options.hpp>
#include <power_grid_model_cpp/utils.hpp>
#include <power_grid_model_cpp/validation.hpp>

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <utility>
#include <vector>

namespace power_grid_model_cpp {
namespace {
using nlohmann::json;

struct SingleNodeInputDataset {
    std::vector<ID> ids;
    std::vector<double> u_rated;
    DatasetConst dataset{"input", false, 1};

    SingleNodeInputDataset(ID id, double value) : ids{id}, u_rated{value} {
        dataset.add_buffer("node", 1, 1, nullptr, nullptr);
        dataset.add_attribute_buffer("node", "id", ids.data());
        dataset.add_attribute_buffer("node", "u_rated", u_rated.data());
    }
};

struct SingleLineInputDataset {
    std::vector<ID> node_ids;
    std::vector<double> node_u_rated;
    std::vector<ID> ids;
    std::vector<ID> from_node;
    std::vector<ID> to_node;
    std::vector<IntS> from_status;
    std::vector<IntS> to_status;
    std::vector<double> r1;
    std::vector<double> x1;
    std::vector<double> c1;
    std::vector<double> tan1;
    std::vector<double> r0;
    std::vector<double> x0;
    std::vector<double> c0;
    std::vector<double> tan0;
    DatasetConst dataset{"input", false, 1};

    SingleLineInputDataset(ID id, IntS from, IntS to, double resistance)
        : node_ids{1},
          node_u_rated{110.0},
          ids{id},
          from_node{1},
          to_node{1},
          from_status{from},
          to_status{to},
          r1{resistance},
          x1{1.0},
          c1{1.0},
          tan1{1.0},
          r0{1.0},
          x0{1.0},
          c0{1.0},
          tan0{1.0} {
        dataset.add_buffer("node", 1, 1, nullptr, nullptr);
        dataset.add_attribute_buffer("node", "id", node_ids.data());
        dataset.add_attribute_buffer("node", "u_rated", node_u_rated.data());
        dataset.add_buffer("line", 1, 1, nullptr, nullptr);
        dataset.add_attribute_buffer("line", "id", ids.data());
        dataset.add_attribute_buffer("line", "from_node", from_node.data());
        dataset.add_attribute_buffer("line", "to_node", to_node.data());
        dataset.add_attribute_buffer("line", "from_status", from_status.data());
        dataset.add_attribute_buffer("line", "to_status", to_status.data());
        dataset.add_attribute_buffer("line", "r1", r1.data());
        dataset.add_attribute_buffer("line", "x1", x1.data());
        dataset.add_attribute_buffer("line", "c1", c1.data());
        dataset.add_attribute_buffer("line", "tan1", tan1.data());
        dataset.add_attribute_buffer("line", "r0", r0.data());
        dataset.add_attribute_buffer("line", "x0", x0.data());
        dataset.add_attribute_buffer("line", "c0", c0.data());
        dataset.add_attribute_buffer("line", "tan0", tan0.data());
    }
};

struct BatchLineUpdateDataset {
    std::vector<ID> ids;
    std::vector<IntS> from_status;
    std::vector<IntS> to_status;
    DatasetConst dataset;

    BatchLineUpdateDataset(std::vector<ID> line_ids, std::vector<IntS> from, std::vector<IntS> to)
        : ids{std::move(line_ids)},
          from_status{std::move(from)},
          to_status{std::move(to)},
          dataset{"update", true, static_cast<Idx>(ids.size())} {
        dataset.add_buffer("line", 1, static_cast<Idx>(ids.size()), nullptr, nullptr);
        dataset.add_attribute_buffer("line", "id", ids.data());
        dataset.add_attribute_buffer("line", "from_status", from_status.data());
        dataset.add_attribute_buffer("line", "to_status", to_status.data());
    }
};

Options make_validation_options() {
    Options options{};
    options.set_experimental_features(PGM_experimental_features_enabled);
    return options;
}
} // namespace

TEST_CASE("C++ validation requires experimental features to be enabled") {
    Options const options{};
    SingleNodeInputDataset const input{1, 110.0};

    CHECK_THROWS_WITH_AS((ValidationReport{input.dataset, options}), doctest::Contains("experimental"),
                         ExperimentalFeature);
    CHECK_THROWS_WITH_AS((ValidationReport{input.dataset, options}), doctest::Contains("experimental"),
                         PowerGridBadRequest);
}

TEST_CASE("C++ input validation returns a valid report") {
    auto options = make_validation_options();
    SingleNodeInputDataset const input{1, 110.0};
    ValidationReport report{input.dataset, options};

    CHECK(report.get() != nullptr);
    CHECK(report.passed());
    auto const report_json = json::parse(report.get_to_zero_terminated_string());
    CHECK(report_json["type"] == "validation_report");
    CHECK(report_json["version"] == "0.1");
    CHECK(report_json["is_batch"] == false);
    CHECK(report_json["valid"] == true);
    CHECK(report_json["results"].empty());
}

TEST_CASE("C++ input validation reports nonpositive u_rated") {
    auto options = make_validation_options();
    SingleNodeInputDataset const input{3, 0.0};
    ValidationReport report{input.dataset, options};

    CHECK(report.get() != nullptr);
    CHECK_FALSE(report.passed());
    CHECK(json::parse(report.get_to_zero_terminated_string()) == json::parse(R"json(
        {
            "type": "validation_report",
            "version": "0.1",
            "is_batch": false,
            "valid": false,
            "results": [
                {
                    "scenario": null,
                    "issues": [
                        {
                            "rule": "not_greater_than_zero",
                            "component": "node",
                            "field": "u_rated",
                            "ids": [3]
                        }
                    ]
                }
            ]
        }
    )json"));
}

TEST_CASE("C++ batch validation reports base-input findings independently") {
    auto options = make_validation_options();
    SingleNodeInputDataset const node_input{4, 110.0};
    SingleLineInputDataset const line_input{10, 2, 1, 1.0};
    BatchLineUpdateDataset const update{{10}, {na_IntS}, {1}};
    ValidationReport input_report{node_input.dataset, options};
    ValidationReport batch_report{line_input.dataset, update.dataset, options};

    CHECK(input_report.passed());
    CHECK_FALSE(batch_report.passed());
    CHECK(json::parse(input_report.get_to_zero_terminated_string())["is_batch"] == false);
    CHECK(json::parse(batch_report.get_to_zero_terminated_string()) == json::parse(R"json(
        {
            "type": "validation_report",
            "version": "0.1",
            "is_batch": true,
            "valid": false,
            "results": [
                {
                    "scenario": null,
                    "issues": [
                        {
                            "rule": "not_boolean",
                            "component": "line",
                            "field": "from_status",
                            "ids": [10]
                        }
                    ]
                }
            ]
        }
    )json"));
}

TEST_CASE("C++ batch validation reports findings for update scenarios") {
    auto options = make_validation_options();
    SingleLineInputDataset const input{10, 1, 1, 1.0};
    BatchLineUpdateDataset const update{{10, 10}, {1, 2}, {1, 1}};
    ValidationReport report{input.dataset, update.dataset, options};

    CHECK_FALSE(report.passed());
    CHECK(json::parse(report.get_to_zero_terminated_string()) == json::parse(R"json(
        {
            "type": "validation_report",
            "version": "0.1",
            "is_batch": true,
            "valid": false,
            "results": [
                {
                    "scenario": 1,
                    "issues": [
                        {
                            "rule": "not_boolean",
                            "component": "line",
                            "field": "from_status",
                            "ids": [10]
                        }
                    ]
                }
            ]
        }
    )json"));
}

TEST_CASE("C++ validate_data helpers") {
    auto options = make_validation_options();

    SUBCASE("input dataset") {
        SingleNodeInputDataset const input{1, 110.0};
        auto report = validate_data(input.dataset, options);
        CHECK(report.passed());
    }

    SUBCASE("batch update dataset") {
        SingleLineInputDataset const input{10, 2, 1, 1.0};
        BatchLineUpdateDataset const update{{10}, {0}, {1}};
        auto report = validate_data(input.dataset, update.dataset, options);
        CHECK(report.passed());
    }
}

TEST_CASE("C++ ValidationReport can be moved") {
    auto options = make_validation_options();
    SingleNodeInputDataset const input{1, 0.0};
    ValidationReport report{input.dataset, options};
    auto const* const raw_report = report.get();

    ValidationReport moved_report{std::move(report)};

    CHECK(moved_report.get() == raw_report);
    CHECK_FALSE(moved_report.passed());
}

} // namespace power_grid_model_cpp
