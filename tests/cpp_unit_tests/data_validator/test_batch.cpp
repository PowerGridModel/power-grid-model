// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include "validation_test_utils.hpp"

#include <power_grid_model/validation/batch.hpp>

#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/enum.hpp>
#include <power_grid_model/common/exception.hpp>
#include <power_grid_model/validation/context.hpp>
#include <power_grid_model/validation/issues.hpp>
#include <power_grid_model/validation/registry.hpp>
#include <power_grid_model/validation/rule_adapters.hpp>

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace power_grid_model;
using namespace power_grid_model::validation;
using namespace power_grid_model::validation::detail;
using namespace power_grid_model::validation::test;

// only relevant values for the mocked rules
constexpr double nan = power_grid_model::nan; // nan is deferred from update to input . In input it fails MockIsNanRule
constexpr double negative = -1.0;             // fails MockIsNegativeRule in both input and update
constexpr double positive = 1.0;              // passes all rules in input and update

enum class InputMode : std::uint8_t { empty, valid_ids, invalid_ids };

class InputDataset {
  public:
    static auto get_dataset(InputMode mode) {
        auto input = make_empty_dataset(false, "input");
        if (mode == InputMode::empty) {
            return input;
        }

        bool const valid_ids = (mode == InputMode::valid_ids);
        // ids are always valid for component 1
        auto const& ids2 = valid_ids ? valid_ids2 : invalid_ids2;
        auto const& ids3 = valid_ids ? valid_ids3 : invalid_ids3;

        input.add_buffer(TestComponent::name, rows1.size(), rows1.size(), nullptr, rows1.data());

        input.add_buffer(TestComponent2::name, ids2.size(), ids2.size(), nullptr, nullptr);
        input.add_attribute_buffer(TestComponent2::name, TestInput::id_name, ids2.data());
        input.add_attribute_buffer(TestComponent2::name, TestInput::value_name, values2.data());

        input.add_buffer(TestComponent3::name, ids3.size(), ids3.size(), nullptr, nullptr);
        input.add_attribute_buffer(TestComponent3::name, TestInput::id_name, ids3.data());
        input.add_attribute_buffer(TestComponent3::name, TestInput::value_name, values3.data());

        return input;
    }

  private:
    // component1
    static constexpr std::array<TestInput, 3> rows1{
        {{.id = 1, .value = positive}, {.id = 2, .value = nan}, {.id = 3, .value = negative}}};

    // component2
    static constexpr std::array<ID, 4> valid_ids2{4, 5, 6, 7};
    static constexpr std::array<ID, 4> invalid_ids2{4, 5, 6, 6}; // within-component duplicate
    static constexpr std::array<double, 4> values2{nan, negative, positive, positive};

    // component3 - input only
    static constexpr std::array<ID, 1> valid_ids3{8};
    static constexpr std::array<ID, 1> invalid_ids3{1}; // cross-component duplicate with component1
    static constexpr std::array<double, 1> values3{nan};
};

class UpdateDataset {
  public:
    static constexpr Idx batch_size{3};

    static auto get_dataset(bool empty = false) {
        auto update = make_empty_dataset(true, "update", batch_size);
        if (empty) {
            return update;
        }

        // component1
        update.add_buffer(TestComponent::name, -1, rows1.size(), indptr1.data(), rows1.data());

        // component2
        update.add_buffer(TestComponent2::name, comp2_per_scenario, values2.size(), nullptr, nullptr);
        update.add_attribute_buffer(TestComponent2::name, TestUpdate::value_name, values2.data());

        // component3 is not updated on purpose

        return update;
    }

  private:
    static constexpr Idx comp2_per_scenario{4};

    // component 1 - sparse
    static constexpr std::array<Idx, 4> indptr1{0, 0, 2, 4};
    static constexpr std::array<TestUpdate, 4> rows1{{
        // scenario 0: empty
        // scenario 1:
        {.id = 1, .value = nan},
        {.id = 2, .value = negative},
        // scenario 2:
        {.id = 2, .value = positive},
        {.id = 3, .value = positive},
    }};

    // component 2 - optional ids
    static constexpr std::array<double, 12> values2{
        // scenario 0:
        positive,
        positive,
        positive,
        positive,
        // scenario 1:
        positive,
        nan,
        negative,
        positive,
        // scenario 2:
        positive,
        positive,
        negative,
        positive,
    };
};

void check_issue(ValidationIssue const& issue, RuleCode code, std::string_view component, std::string_view field,
                 std::vector<ID> const& ids) {
    CHECK(issue.rule == code);
    CHECK(issue.component == component);
    CHECK(issue.field == field);
    CHECK(issue.ids == ids);
}
} // namespace

TEST_CASE("Batch validation orchestration") {
    SUBCASE("validate dataset types before running rules") {
        auto const input = make_empty_dataset(false, "input");
        auto const update = make_empty_dataset(false, "update");
        bool called = false;
        RuleDefinition rule{
            .code = RuleCode::not_boolean,
            .fields = {"status"},
            .apply = [&called](std::string_view, ValidationContext const&, Issues&, Idx) { called = true; }};
        ValidationRegistry const registry{{.component = TestComponent::name, .input_rules = {}, .batch_rules = {rule}}};

        CHECK_THROWS_AS(validate_batch_with_registry(input, update, {}, registry), InvalidArguments);
        CHECK_FALSE(called);
    }

    SUBCASE("batch size zero returns valid report without running rules") {
        auto const input = InputDataset::get_dataset(InputMode::invalid_ids);
        auto const update = make_empty_dataset(true, "update", 0);

        bool called = false;
        RuleDefinition batch_rule{
            .code = RuleCode::not_boolean,
            .fields = {"status"},
            .apply = [&called](std::string_view, ValidationContext const&, Issues&, Idx) { called = true; }};

        ValidationRegistry const registry{
            {.component = TestComponent::name, .input_rules = {}, .batch_rules = {batch_rule}}};

        auto const report = validate_batch_with_registry(input, update, {}, registry);

        CHECK(report.is_batch);
        CHECK(report.valid());
        CHECK(report.scopes.empty());
        CHECK_FALSE(called);
    }

    SUBCASE("empty registry checks input ids only") {
        auto const generate_report = [](InputMode input_mode, bool update_empty) {
            auto const input = InputDataset::get_dataset(input_mode);
            auto const update = UpdateDataset::get_dataset(update_empty);
            return validate_batch_with_registry(input, update, {}, {});
        };

        auto const check_report = [](ValidationReport const& report, InputMode input_mode) {
            CHECK(report.is_batch);
            if (input_mode == InputMode::invalid_ids) {
                CHECK_FALSE(report.valid());
                REQUIRE(report.scopes.size() == 1);
                CHECK(report.scopes.front().scenario == na_Idx);
                REQUIRE(report.scopes.front().issues.size() == 3);
                check_issue(report.scopes.front().issues[0], RuleCode::not_unique, TestComponent::name,
                            TestInput::id_name, {1});
                check_issue(report.scopes.front().issues[1], RuleCode::not_unique, TestComponent2::name,
                            TestInput::id_name, {6});
                check_issue(report.scopes.front().issues[2], RuleCode::not_unique, TestComponent3::name,
                            TestInput::id_name, {1});
            } else {
                CHECK(report.valid());
                CHECK(report.scopes.empty());
            }
        };

        for (auto const input_mode : {InputMode::empty, InputMode::valid_ids, InputMode::invalid_ids}) {
            for (bool const update_empty : {true, false}) {
                auto const report = generate_report(input_mode, update_empty);
                check_report(report, input_mode);
            }
        }
    }

    SUBCASE("sweep input-batch combinations with multiple rules per component") {
        struct RuleConfig {
            bool has_input_rules{};
            bool has_batch_rules{};
        };

        auto const input_rules = std::vector<RuleDefinition>{
            make_unary_rule<&TestInput::value>(TestInput::value_name, mock_is_nan),
            make_unary_rule<&TestInput::value>(TestInput::value_name, mock_is_negative),
        };
        auto const batch_rules = std::vector<RuleDefinition>{
            make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, mock_is_nan),
            make_update_unary_rule<&TestUpdate::value>(TestUpdate::value_name, mock_is_negative),
        };

        auto const generate_registry = [&input_rules, &batch_rules](RuleConfig const& config) {
            return ValidationRegistry{
                {.component = TestComponent::name,
                 .input_rules = config.has_input_rules ? input_rules : std::vector<RuleDefinition>{},
                 .batch_rules = config.has_batch_rules ? batch_rules : std::vector<RuleDefinition>{}},
                {.component = TestComponent2::name,
                 .input_rules = config.has_input_rules ? input_rules : std::vector<RuleDefinition>{},
                 .batch_rules = config.has_batch_rules ? batch_rules : std::vector<RuleDefinition>{}},
                {.component = TestComponent3::name,
                 .input_rules = config.has_input_rules ? input_rules : std::vector<RuleDefinition>{},
                 .batch_rules = config.has_batch_rules ? batch_rules : std::vector<RuleDefinition>{}},
            };
        };

        auto const generate_report = [&generate_registry](RuleConfig rule_config, InputMode input_mode,
                                                          bool update_empty) {
            auto const registry = generate_registry(rule_config);
            auto const input = InputDataset::get_dataset(input_mode);
            auto const update = UpdateDataset::get_dataset(update_empty);
            return validate_batch_with_registry(input, update, {}, registry);
        };

        SUBCASE("input rules, InputMode::empty") {
            RuleConfig const rule_config{.has_input_rules = true, .has_batch_rules = false};

            for (auto const update_empty : {true, false}) {
                auto const report = generate_report(rule_config, InputMode::empty, update_empty);

                CHECK(report.is_batch);
                CHECK(report.valid());
                CHECK(report.scopes.empty());
            }
        }
        SUBCASE("input rules, InputMode::valid_ids") {
            RuleConfig const rule_config{.has_input_rules = true, .has_batch_rules = false};

            for (auto const update_empty : {true, false}) {
                auto const report = generate_report(rule_config, InputMode::valid_ids, update_empty);

                CHECK(report.is_batch);
                CHECK_FALSE(report.valid());
                REQUIRE(report.scopes.size() == 1);
                CHECK(report.scopes.front().scenario == na_Idx);
                REQUIRE(report.scopes.front().issues.size() == 5);

                // component 1
                check_issue(report.scopes.front().issues[0], RuleCode::missing_value, TestComponent::name,
                            TestInput::value_name, {2});
                check_issue(report.scopes.front().issues[1], RuleCode::not_greater_than_zero, TestComponent::name,
                            TestInput::value_name, {3});

                // component 2
                check_issue(report.scopes.front().issues[2], RuleCode::missing_value, TestComponent2::name,
                            TestInput::value_name, {4});
                check_issue(report.scopes.front().issues[3], RuleCode::not_greater_than_zero, TestComponent2::name,
                            TestInput::value_name, {5});

                // component 3
                check_issue(report.scopes.front().issues[4], RuleCode::missing_value, TestComponent3::name,
                            TestInput::value_name, {8});
            }
        }
        SUBCASE("input rules, InputMode::invalid_ids") {
            RuleConfig const rule_config{.has_input_rules = true, .has_batch_rules = false};

            for (auto const update_empty : {true, false}) {
                auto const report = generate_report(rule_config, InputMode::invalid_ids, update_empty);

                CHECK_FALSE(report.valid());
                REQUIRE(report.scopes.size() == 1);
                CHECK(report.scopes.front().scenario == na_Idx);
                REQUIRE(report.scopes.front().issues.size() == 8);

                // IDs sweep check
                check_issue(report.scopes.front().issues[0], RuleCode::not_unique, TestComponent::name,
                            TestInput::id_name, {1});
                check_issue(report.scopes.front().issues[1], RuleCode::not_unique, TestComponent2::name,
                            TestInput::id_name, {6});
                check_issue(report.scopes.front().issues[2], RuleCode::not_unique, TestComponent3::name,
                            TestInput::id_name, {1});

                // component 1
                check_issue(report.scopes.front().issues[3], RuleCode::missing_value, TestComponent::name,
                            TestInput::value_name, {2});
                check_issue(report.scopes.front().issues[4], RuleCode::not_greater_than_zero, TestComponent::name,
                            TestInput::value_name, {3});

                // component 2
                check_issue(report.scopes.front().issues[5], RuleCode::missing_value, TestComponent2::name,
                            TestInput::value_name, {4});
                check_issue(report.scopes.front().issues[6], RuleCode::not_greater_than_zero, TestComponent2::name,
                            TestInput::value_name, {5});

                // component 3
                check_issue(report.scopes.front().issues[7], RuleCode::missing_value, TestComponent3::name,
                            TestInput::value_name, {1});
            }
        }
        SUBCASE("batch rules, InputMode::empty, no update") {
            RuleConfig const rule_config{.has_input_rules = false, .has_batch_rules = true};
            auto const report = generate_report(rule_config, InputMode::empty, true);

            CHECK(report.is_batch);
            CHECK(report.valid());
            CHECK(report.scopes.empty());
        }
        SUBCASE("batch rules, InputMode::valid_ids, no update") {
            RuleConfig const rule_config{.has_input_rules = false, .has_batch_rules = true};
            auto const report = generate_report(rule_config, InputMode::valid_ids, true);

            CHECK(report.is_batch);
            CHECK(report.valid());
            CHECK(report.scopes.empty());
        }
        SUBCASE("batch rules, InputMode::invalid_ids, no update") {
            RuleConfig const rule_config{.has_input_rules = false, .has_batch_rules = true};
            auto const report = generate_report(rule_config, InputMode::invalid_ids, true);

            CHECK(report.is_batch);
            CHECK_FALSE(report.valid());
            REQUIRE(report.scopes.size() == 1);
            CHECK(report.scopes.front().scenario == na_Idx);
            REQUIRE(report.scopes.front().issues.size() == 3);

            // IDs sweep check
            check_issue(report.scopes.front().issues[0], RuleCode::not_unique, TestComponent::name, TestInput::id_name,
                        {1});
            check_issue(report.scopes.front().issues[1], RuleCode::not_unique, TestComponent2::name, TestInput::id_name,
                        {6});
            check_issue(report.scopes.front().issues[2], RuleCode::not_unique, TestComponent3::name, TestInput::id_name,
                        {1});
        }
        SUBCASE("batch rules, InputMode::valid_ids, with update") {
            RuleConfig const rule_config{.has_input_rules = false, .has_batch_rules = true};
            auto const report = generate_report(rule_config, InputMode::valid_ids, false);

            CHECK(report.is_batch);
            CHECK_FALSE(report.valid());
            REQUIRE(report.scopes.size() == 2);

            // scenario 1
            CHECK(report.scopes[0].scenario == 1);
            REQUIRE(report.scopes[0].issues.size() == 2);
            check_issue(report.scopes[0].issues[0], RuleCode::not_greater_than_zero, TestComponent::name,
                        TestUpdate::value_name, {2});
            check_issue(report.scopes[0].issues[1], RuleCode::not_greater_than_zero, TestComponent2::name,
                        TestUpdate::value_name, {6});

            // scenario 2
            CHECK(report.scopes[1].scenario == 2);
            REQUIRE(report.scopes[1].issues.size() == 1);
            check_issue(report.scopes[1].issues[0], RuleCode::not_greater_than_zero, TestComponent2::name,
                        TestUpdate::value_name, {6});
        }
        SUBCASE("batch rules, InputMode::invalid_ids, with update") {
            RuleConfig const rule_config{.has_input_rules = false, .has_batch_rules = true};
            auto const report = generate_report(rule_config, InputMode::invalid_ids, false);

            CHECK(report.is_batch);
            CHECK_FALSE(report.valid());
            REQUIRE(report.scopes.size() == 3);

            // IDs sweep check
            CHECK(report.scopes[0].scenario == na_Idx);
            REQUIRE(report.scopes[0].issues.size() == 3);
            check_issue(report.scopes[0].issues[0], RuleCode::not_unique, TestComponent::name, TestInput::id_name, {1});
            check_issue(report.scopes[0].issues[1], RuleCode::not_unique, TestComponent2::name, TestInput::id_name,
                        {6});
            check_issue(report.scopes[0].issues[2], RuleCode::not_unique, TestComponent3::name, TestInput::id_name,
                        {1});

            // scenario 1
            CHECK(report.scopes[1].scenario == 1);
            REQUIRE(report.scopes[1].issues.size() == 2);
            check_issue(report.scopes[1].issues[0], RuleCode::not_greater_than_zero, TestComponent::name,
                        TestUpdate::value_name, {2});
            check_issue(report.scopes[1].issues[1], RuleCode::not_greater_than_zero, TestComponent2::name,
                        TestUpdate::value_name, {6});

            // scenario 2
            CHECK(report.scopes[2].scenario == 2);
            REQUIRE(report.scopes[2].issues.size() == 1);
            check_issue(report.scopes[2].issues[0], RuleCode::not_greater_than_zero, TestComponent2::name,
                        TestUpdate::value_name, {6});
        }
        SUBCASE("input and batch rules, InputMode::empty, no update") {
            RuleConfig const rule_config{.has_input_rules = true, .has_batch_rules = true};
            auto const report = generate_report(rule_config, InputMode::empty, true);

            CHECK(report.is_batch);
            CHECK(report.valid());
            CHECK(report.scopes.empty());
        }
        SUBCASE("input and batch rules, InputMode::valid_ids, no update") {
            RuleConfig const rule_config{.has_input_rules = true, .has_batch_rules = true};
            auto const report = generate_report(rule_config, InputMode::valid_ids, true);

            CHECK(report.is_batch);
            CHECK_FALSE(report.valid());
            REQUIRE(report.scopes.size() == 1);
            CHECK(report.scopes.front().scenario == na_Idx);
            REQUIRE(report.scopes.front().issues.size() == 5);

            // component 1
            check_issue(report.scopes.front().issues[0], RuleCode::missing_value, TestComponent::name,
                        TestInput::value_name, {2});
            check_issue(report.scopes.front().issues[1], RuleCode::not_greater_than_zero, TestComponent::name,
                        TestInput::value_name, {3});

            // component 2
            check_issue(report.scopes.front().issues[2], RuleCode::missing_value, TestComponent2::name,
                        TestInput::value_name, {4});
            check_issue(report.scopes.front().issues[3], RuleCode::not_greater_than_zero, TestComponent2::name,
                        TestInput::value_name, {5});

            // component 3
            check_issue(report.scopes.front().issues[4], RuleCode::missing_value, TestComponent3::name,
                        TestInput::value_name, {8});
        }
        SUBCASE("input and batch rules, InputMode::invalid_ids, no update") {
            RuleConfig const rule_config{.has_input_rules = true, .has_batch_rules = true};
            auto const report = generate_report(rule_config, InputMode::invalid_ids, true);

            CHECK(report.is_batch);
            CHECK_FALSE(report.valid());
            REQUIRE(report.scopes.size() == 1);
            CHECK(report.scopes.front().scenario == na_Idx);
            REQUIRE(report.scopes.front().issues.size() == 8);

            // IDs sweep check
            check_issue(report.scopes.front().issues[0], RuleCode::not_unique, TestComponent::name, TestInput::id_name,
                        {1});
            check_issue(report.scopes.front().issues[1], RuleCode::not_unique, TestComponent2::name, TestInput::id_name,
                        {6});
            check_issue(report.scopes.front().issues[2], RuleCode::not_unique, TestComponent3::name, TestInput::id_name,
                        {1});

            // component 1
            check_issue(report.scopes.front().issues[3], RuleCode::missing_value, TestComponent::name,
                        TestInput::value_name, {2});
            check_issue(report.scopes.front().issues[4], RuleCode::not_greater_than_zero, TestComponent::name,
                        TestInput::value_name, {3});

            // component 2
            check_issue(report.scopes.front().issues[5], RuleCode::missing_value, TestComponent2::name,
                        TestInput::value_name, {4});
            check_issue(report.scopes.front().issues[6], RuleCode::not_greater_than_zero, TestComponent2::name,
                        TestInput::value_name, {5});

            // component 3
            check_issue(report.scopes.front().issues[7], RuleCode::missing_value, TestComponent3::name,
                        TestInput::value_name, {1});
        }
        SUBCASE("input and batch rules, InputMode::valid_ids, with update") {
            RuleConfig const rule_config{.has_input_rules = true, .has_batch_rules = true};
            auto const report = generate_report(rule_config, InputMode::valid_ids, false);

            CHECK(report.is_batch);
            CHECK_FALSE(report.valid());
            REQUIRE(report.scopes.size() == 3);

            // final input sweep
            CHECK(report.scopes[0].scenario == na_Idx);
            REQUIRE(report.scopes[0].issues.size() == 4);
            check_issue(report.scopes[0].issues[0], RuleCode::missing_value, TestComponent::name, TestInput::value_name,
                        {2});
            check_issue(report.scopes[0].issues[1], RuleCode::not_greater_than_zero, TestComponent::name,
                        TestInput::value_name, {3});
            check_issue(report.scopes[0].issues[2], RuleCode::not_greater_than_zero, TestComponent2::name,
                        TestInput::value_name, {5});
            check_issue(report.scopes[0].issues[3], RuleCode::missing_value, TestComponent3::name,
                        TestInput::value_name, {8});

            // scenario 1
            CHECK(report.scopes[1].scenario == 1);
            REQUIRE(report.scopes[1].issues.size() == 2);
            check_issue(report.scopes[1].issues[0], RuleCode::not_greater_than_zero, TestComponent::name,
                        TestUpdate::value_name, {2});
            check_issue(report.scopes[1].issues[1], RuleCode::not_greater_than_zero, TestComponent2::name,
                        TestUpdate::value_name, {6});

            // scenario 2
            CHECK(report.scopes[2].scenario == 2);
            REQUIRE(report.scopes[2].issues.size() == 1);
            check_issue(report.scopes[2].issues[0], RuleCode::not_greater_than_zero, TestComponent2::name,
                        TestUpdate::value_name, {6});
        }
        SUBCASE("input and batch rules, InputMode::invalid_ids, with update") {
            RuleConfig const rule_config{.has_input_rules = true, .has_batch_rules = true};
            auto const report = generate_report(rule_config, InputMode::invalid_ids, false);

            CHECK(report.is_batch);
            CHECK_FALSE(report.valid());
            REQUIRE(report.scopes.size() == 3);

            // IDs sweep + final input sweep
            CHECK(report.scopes[0].scenario == na_Idx);
            REQUIRE(report.scopes[0].issues.size() == 7);
            check_issue(report.scopes[0].issues[0], RuleCode::not_unique, TestComponent::name, TestInput::id_name, {1});
            check_issue(report.scopes[0].issues[1], RuleCode::not_unique, TestComponent2::name, TestInput::id_name,
                        {6});
            check_issue(report.scopes[0].issues[2], RuleCode::not_unique, TestComponent3::name, TestInput::id_name,
                        {1});
            check_issue(report.scopes[0].issues[3], RuleCode::missing_value, TestComponent::name, TestInput::value_name,
                        {2});
            check_issue(report.scopes[0].issues[4], RuleCode::not_greater_than_zero, TestComponent::name,
                        TestInput::value_name, {3});
            check_issue(report.scopes[0].issues[5], RuleCode::not_greater_than_zero, TestComponent2::name,
                        TestInput::value_name, {5});
            check_issue(report.scopes[0].issues[6], RuleCode::missing_value, TestComponent3::name,
                        TestInput::value_name, {1});

            // scenario 1
            CHECK(report.scopes[1].scenario == 1);
            REQUIRE(report.scopes[1].issues.size() == 2);
            check_issue(report.scopes[1].issues[0], RuleCode::not_greater_than_zero, TestComponent::name,
                        TestUpdate::value_name, {2});
            check_issue(report.scopes[1].issues[1], RuleCode::not_greater_than_zero, TestComponent2::name,
                        TestUpdate::value_name, {6});

            // scenario 2
            CHECK(report.scopes[2].scenario == 2);
            REQUIRE(report.scopes[2].issues.size() == 1);
            check_issue(report.scopes[2].issues[0], RuleCode::not_greater_than_zero, TestComponent2::name,
                        TestUpdate::value_name, {6});
        }
    }
}

TEST_CASE("report_issues for batch validation") {
    SUBCASE("empty input and batch issues returns valid report") {
        auto const report = report_issues({}, std::vector<Issues>(3));

        CHECK(report.is_batch);
        CHECK(report.valid());
        CHECK(report.scopes.empty());
    }

    SUBCASE("only input issues produces na_Idx scope") {
        Issues input_issues;
        add_issue(input_issues, RuleCode::not_unique, TestComponent::name, TestInput::id_name, {1});

        auto const report = report_issues(std::move(input_issues), std::vector<Issues>(2));

        CHECK(report.is_batch);
        CHECK_FALSE(report.valid());
        REQUIRE(report.scopes.size() == 1);
        CHECK(report.scopes[0].scenario == na_Idx);
        REQUIRE(report.scopes[0].issues.size() == 1);
        check_issue(report.scopes[0].issues[0], RuleCode::not_unique, TestComponent::name, TestInput::id_name, {1});
    }

    SUBCASE("only failing scenarios are included in order") {
        std::vector<Issues> batch_issues(3);
        add_issue(batch_issues[1], RuleCode::not_boolean, TestComponent::name, TestUpdate::value_name, {2});
        add_issue(batch_issues[2], RuleCode::not_greater_than_zero, TestComponent2::name, TestUpdate::value_name,
                  {4, 6});

        auto const report = report_issues({}, std::move(batch_issues));

        CHECK(report.is_batch);
        CHECK_FALSE(report.valid());
        REQUIRE(report.scopes.size() == 2);
        CHECK(report.scopes[0].scenario == 1);
        check_issue(report.scopes[0].issues[0], RuleCode::not_boolean, TestComponent::name, TestUpdate::value_name,
                    {2});
        CHECK(report.scopes[1].scenario == 2);
        check_issue(report.scopes[1].issues[0], RuleCode::not_greater_than_zero, TestComponent2::name,
                    TestUpdate::value_name, {4, 6});
    }

    SUBCASE("places na_Idx scope before failing scenario scopes") {
        Issues input_issues;
        add_issue(input_issues, RuleCode::missing_value, TestComponent::name, TestInput::value_name, {2});

        std::vector<Issues> batch_issues(2);
        add_issue(batch_issues[1], RuleCode::not_boolean, TestComponent2::name, TestUpdate::value_name, {5});

        auto const report = report_issues(std::move(input_issues), std::move(batch_issues));

        CHECK(report.is_batch);
        CHECK_FALSE(report.valid());
        REQUIRE(report.scopes.size() == 2);
        CHECK(report.scopes[0].scenario == na_Idx);
        check_issue(report.scopes[0].issues[0], RuleCode::missing_value, TestComponent::name, TestInput::value_name,
                    {2});
        CHECK(report.scopes[1].scenario == 1);
        check_issue(report.scopes[1].issues[0], RuleCode::not_boolean, TestComponent2::name, TestUpdate::value_name,
                    {5});
    }
}
