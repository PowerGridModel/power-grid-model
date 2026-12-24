// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include <power_grid_model/validation/rules.hpp>

#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/exception.hpp>
#include <power_grid_model/common/three_phase_tensor.hpp>
#include <power_grid_model/validation/context.hpp>
#include <power_grid_model/validation/issues.hpp>

#include <doctest/doctest.h>

#include <array>
#include <limits>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace power_grid_model {
namespace {
enum class TestEnum : power_grid_model::IntS { foo = 0, bar = 1, baz = 3 };
enum class TestEnumWithNan : power_grid_model::IntS { foo = 0, bar = 1, nan = na_IntS };
constexpr bool is_valid(TestEnum value) {
    switch (value) {
        using enum TestEnum;
    case foo:
    case bar:
    case baz:
        return true;
    default:
        return false;
    }
}
constexpr bool is_valid(TestEnumWithNan value) {
    switch (value) {
        using enum TestEnumWithNan;
    case foo:
    case bar:
    case nan:
        return true;
    default:
        return false;
    }
}
} // namespace

namespace validation::rules {
namespace {
static_assert(rule_c<Required, IntS>);
static_assert(rule_c<Required, ID>);
static_assert(rule_c<Required, double>);
static_assert(rule_c<Required, RealValue<symmetric_t>>);
static_assert(rule_c<Required, RealValue<asymmetric_t>>);
static_assert(rule_c<Required, TestEnum>);
static_assert(rule_c<Required, TestEnumWithNan>);
static_assert(rule_c<Finite, double>);
static_assert(rule_c<Finite, RealValue<symmetric_t>>);
static_assert(rule_c<Finite, RealValue<asymmetric_t>>);
static_assert(rule_c<GreaterThanZero, double>);
static_assert(rule_c<GreaterThanZero, RealValue<symmetric_t>>);
static_assert(rule_c<GreaterThanZero, RealValue<asymmetric_t>>);
static_assert(rule_c<GreaterThanZero, double>);
static_assert(rule_c<GreaterThanZero, RealValue<symmetric_t>>);
static_assert(rule_c<GreaterThanZero, RealValue<asymmetric_t>>);
static_assert(rule_c<LessThanOne, double>);
static_assert(rule_c<LessThanOrEqualTo<2.0>, double>);
static_assert(rule_c<GreaterThanOrEqualToZero, double>);
static_assert(rule_c<InInclusiveRange<1, 2>, IntS>);
static_assert(rule_c<Boolean, IntS>);
static_assert(rule_c<Enum<TestEnum>, TestEnum>);
static_assert(rule_c<Enum<TestEnumWithNan>, TestEnumWithNan>);
static_assert(rule_c<Unique, bool>);
static_assert(!rule_c<NotBothZero, double>);

static_assert(filtered_rule_c<FilteredValidId<int>, ID, int>);
static_assert(!filtered_rule_c<FilteredValidId<int>, ID, double>);

} // namespace
} // namespace validation::rules
} // namespace power_grid_model

TEST_CASE("Validation rules") {
    using namespace power_grid_model;
    using namespace power_grid_model::validation;

    SUBCASE("reports missing floating, ID, and status values") {
        constexpr auto ids = std::array{ID{1}, ID{2}};
        Issues issues;

        constexpr auto floating_values = std::array{power_grid_model::nan, 1.0};
        rules::apply(rules::is_required, floating_values, ids, "test", "floating", issues);

        constexpr auto id_values = std::array{na_IntID, ID{4}};
        rules::apply(rules::is_required, id_values, ids, "test", "id", issues);

        constexpr auto status_values = std::array{na_IntS, IntS{1}};
        rules::apply(rules::is_required, status_values, ids, "test", "status", issues);

        REQUIRE(issues.size() == 3);
        CHECK(issues[0].rule == RuleCode::missing_value);
        CHECK(issues[0].fields == std::vector<std::string>{"floating"});
        CHECK(issues[0].ids == std::vector<ID>{1});
        CHECK(issues[1].fields == std::vector<std::string>{"id"});
        CHECK(issues[1].ids == std::vector<ID>{1});
        CHECK(issues[2].fields == std::vector<std::string>{"status"});
        CHECK(issues[2].ids == std::vector<ID>{1});
    }

    SUBCASE("reports nothing for empty ranges and accepts standard containers") {
        constexpr std::array<double, 0> no_values{};
        constexpr std::array<ID, 0> no_ids{};
        static_assert(no_values.size() == no_ids.size());

        Issues issues;
        rules::apply(rules::is_required, no_values, no_ids, "test", "value", issues);
        CHECK(issues.empty());

        std::vector<double> const values{2.0, power_grid_model::nan, 3.0};
        std::vector<ID> const ids{7, 8, 9};
        REQUIRE(values.size() == ids.size());
        rules::apply(rules::is_required, values, ids, "test", "value", issues);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().ids == std::vector<ID>{8});
    }

    SUBCASE("finite reports both infinities but not NaN or finite values") {
        constexpr auto values = std::array{std::numeric_limits<double>::infinity(),
                                           -std::numeric_limits<double>::infinity(), power_grid_model::nan, 5.0};
        constexpr auto ids = std::array{ID{1}, ID{2}, ID{3}, ID{4}};
        static_assert(values.size() == ids.size());

        Issues issues;
        rules::apply(rules::is_finite, values, ids, "test", "value", issues);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::infinity);
        CHECK(issues.front().ids == std::vector<ID>{1, 2});
    }

    SUBCASE("finite on asymmetric values reports when any of the phases are positive or negative infinity but not NaN "
            "or finite values") {
        using AsymValue = power_grid_model::RealValue<asymmetric_t>;
        auto const values =
            std::array{AsymValue{std::numeric_limits<double>::infinity(), 0, 0},
                       AsymValue{-std::numeric_limits<double>::infinity(), 0, 0},
                       AsymValue{power_grid_model::nan, 0, 0},
                       AsymValue{5.0, 0, 0},
                       AsymValue{0, std::numeric_limits<double>::infinity(), 0},
                       AsymValue{0, -std::numeric_limits<double>::infinity(), 0},
                       AsymValue{0, power_grid_model::nan, 0},
                       AsymValue{0, 5.0, 0},
                       AsymValue{0, 0, std::numeric_limits<double>::infinity()},
                       AsymValue{0, 0, -std::numeric_limits<double>::infinity()},
                       AsymValue{0, 0, power_grid_model::nan},
                       AsymValue{0, 0, 5.0},
                       AsymValue{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), 0},
                       AsymValue{-std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), 0},
                       AsymValue{0, std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()},
                       AsymValue{std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(),
                                 std::numeric_limits<double>::infinity()}};
        constexpr auto ids = std::array{ID{1}, ID{2},  ID{3},  ID{4},  ID{5},  ID{6},  ID{7},  ID{8},
                                        ID{9}, ID{10}, ID{11}, ID{12}, ID{13}, ID{14}, ID{15}, ID{16}};
        REQUIRE(values.size() == ids.size());

        Issues issues;
        rules::apply(rules::is_finite, values, ids, "test", "value", issues);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::infinity);
        CHECK(issues.front().ids == std::vector<ID>{1, 2, 5, 6, 9, 10, 13, 14, 15, 16});
    }

    SUBCASE("greater-than-zero reports zero and negative values, but not NaN or infinity") {
        constexpr auto values =
            std::array{0.0, -0.0, -1.0, power_grid_model::nan, std::numeric_limits<double>::infinity()};
        constexpr auto ids = std::array{ID{1}, ID{2}, ID{3}, ID{4}, ID{5}};
        static_assert(values.size() == ids.size());

        Issues issues;
        rules::apply(rules::is_greater_than_zero, values, ids, "test", "value", issues);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::not_greater_than_zero);
        CHECK(issues.front().ids == std::vector<ID>{1, 2, 3});
    }

    SUBCASE("less-than-one reports greater than or equal to one and infinity, but not (1 - epsilon), 0, negative "
            "values, NaN") {
        constexpr auto one_minus_infinitesimal = 1.0 - std::numeric_limits<double>::epsilon();
        static_assert(one_minus_infinitesimal < 1.0);

        constexpr auto values = std::array{1.0,
                                           one_minus_infinitesimal,
                                           2.0,
                                           0.0,
                                           -0.0,
                                           -1.0,
                                           power_grid_model::nan,
                                           std::numeric_limits<double>::infinity()};
        constexpr auto ids = std::array{ID{1}, ID{2}, ID{3}, ID{4}, ID{5}, ID{6}, ID{7}, ID{8}};
        static_assert(values.size() == ids.size());

        Issues issues;
        rules::apply(rules::is_less_than_one, values, ids, "test", "value", issues);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::not_less_than_one);
        CHECK(issues.front().ids == std::vector<ID>{1, 3, 8});
    }

    SUBCASE("is-in-inclusive-range reports values less than the provided lower bound and greater than the provided "
            "upper bound, but not the lower bound, upper bound, or anything in between") {
        constexpr auto values = std::array{0, 1, -1, 2, -3, 3};
        constexpr auto ids = std::array{ID{1}, ID{2}, ID{3}, ID{4}, ID{5}, ID{6}};
        static_assert(values.size() == ids.size());

        Issues issues;
        rules::apply(rules::is_in_inclusive_range<-1, 2>, values, ids, "test", "value", issues);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::not_in_inclusive_range);
        CHECK(issues.front().ids == std::vector<ID>{5, 6});
    }

    SUBCASE("floating inclusive upper bound reports values greater than the bound, but not lower or equal values or "
            "NaN") {
        constexpr auto values =
            std::array{-std::numeric_limits<double>::infinity(), -1.0, 2.0, 2.5, power_grid_model::nan,
                       std::numeric_limits<double>::infinity()};
        constexpr auto ids = std::array{ID{1}, ID{2}, ID{3}, ID{4}, ID{5}, ID{6}};
        static_assert(values.size() == ids.size());

        constexpr auto rule_matches_boundary_semantics = [] {
            constexpr auto rule = rules::is_less_than_or_equal_to<2.0>;
            return !rule(-1.0F) && !rule(2.0F) && rule(2.5F);
        };
        static_assert(rule_matches_boundary_semantics());

        CHECK(rule_matches_boundary_semantics());

        Issues issues;
        rules::apply(rules::is_less_than_or_equal_to<2.0>, values, ids, "test", "value", issues);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::not_less_than_or_equal_to);
        CHECK(issues.front().ids == std::vector<ID>{4, 6});
    }

    SUBCASE("boolean reports values other than zero and one, including missing status") {
        constexpr auto values = std::array{IntS{0}, IntS{1}, IntS{2}, IntS{-1}, IntS{na_IntS}};
        constexpr auto ids = std::array{ID{10}, ID{11}, ID{12}, ID{13}, ID{14}};
        static_assert(values.size() == ids.size());

        Issues issues;
        rules::apply(rules::is_boolean, values, ids, "test", "status", issues);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::not_boolean);
        CHECK(issues.front().ids == std::vector<ID>{12, 13, 14});
    }

    SUBCASE("enum reports values other than values allowed by is_valid, but not missing status") {
        using enum TestEnum;

        constexpr auto values = std::array{
            std::to_underlying(foo),
            std::to_underlying(bar),
            std::to_underlying(baz),
            IntS{2},      // invalid
            IntS{-1},     // invalid
            IntS{na_IntS} // valid
        };
        constexpr auto ids = std::array{ID{10}, ID{11}, ID{12}, ID{13}, ID{14}, ID{15}};
        static_assert(values.size() == ids.size());

        Issues issues;
        rules::apply(rules::is_enum<TestEnum>, values, ids, "test", "status", issues);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::not_valid_enum);
        CHECK(issues.front().ids == std::vector<ID>{13, 14});
    }

    SUBCASE("enum reports values other than values allowed by is_valid; na_IntS as valid enum value is supported") {
        using enum TestEnumWithNan;

        constexpr auto values = std::array{std::to_underlying(foo),
                                           std::to_underlying(bar),
                                           std::to_underlying(nan),
                                           IntS{2},  // invalid
                                           IntS{-1}, // invalid
                                           IntS{na_IntS}};
        constexpr auto ids = std::array{ID{10}, ID{11}, ID{12}, ID{13}, ID{14}, ID{15}};
        static_assert(values.size() == ids.size());

        Issues issues;
        rules::apply(rules::is_enum<TestEnumWithNan>, values, ids, "test", "status", issues);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::not_valid_enum);
        CHECK(issues.front().ids == std::vector<ID>{13, 14});
    }

    SUBCASE("unique reports values that are not unique") {
        using namespace power_grid_model;
        using namespace power_grid_model::validation;

        constexpr auto is_unique = std::array{true, false, true};
        constexpr auto ids = std::array{ID{1}, ID{2}, ID{3}};
        static_assert(is_unique.size() == ids.size());

        Issues issues;
        rules::apply(rules::Unique{}, is_unique, ids, "test", "id", issues);

        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::not_unique);
        CHECK(issues.front().ids == std::vector<ID>{2});
    }

    SUBCASE("filtered valid id only checks ids with a filter value in the table") {
        using namespace std::string_view_literals;

        IDToComponentElementMap const id_map{{1, {.component_type = "node", .element_idx = 0}},
                                             {2, {.component_type = "source", .element_idx = 0}}};
        using FilterTableEntry = std::pair<int, std::span<std::string_view const>>;
        static constexpr std::array nodes{"node"sv};
        static constexpr std::array sources{"source"sv};
        static constexpr std::array table{FilterTableEntry{10, nodes}, FilterTableEntry{20, sources}};
        rules::FilteredValidId<int> const rule{.id_to_component_element_map = id_map,
                                               .filter_to_ref_components = table};

        CHECK_FALSE(rule(1, 10));
        CHECK_FALSE(rule(2, 20));
        CHECK(rule(2, 10));
        CHECK(rule(1, 20));
        CHECK(rule(3, 10));
        CHECK(rule(na_IntID, 20));
        CHECK_FALSE(rule(3, 30));
    }

    SUBCASE("not-both-zero reports IDs where both values are zero") {
        constexpr auto ids = std::array{ID{1}};
        constexpr auto first_value = 0.0;
        constexpr auto second_value = 0.0;
        Issues issues;

        CHECK(rules::not_both_zero(first_value, second_value));
        add_issue(issues, rules::NotBothZero::code, "test", std::vector<std::string_view>{"first", "second"},
                  std::vector<ID>{ids.front()});
        REQUIRE(issues.size() == 1);
        CHECK(issues.front().rule == RuleCode::two_values_zero);
    }

    SUBCASE("dynamic greater-or-equal rules compare fields and ratios") {
        CHECK_FALSE(rules::is_greater_or_equal(3.0, 2.0));
        CHECK(rules::is_greater_or_equal(1.0, 2.0));
        CHECK(rules::is_greater_or_equal_ratio(0.01, 2.0, 100.0));
        CHECK_FALSE(rules::is_greater_or_equal_ratio(0.02, 2.0, 100.0));
        CHECK_FALSE(rules::is_greater_or_equal(power_grid_model::nan, 2.0));
        CHECK_FALSE(rules::is_greater_or_equal_ratio(0.01, power_grid_model::nan, 100.0));
    }

    SUBCASE("transformer clocks follow winding parity") {
        CHECK_FALSE(rules::valid_transformer_clock(0, WindingType::wye, WindingType::wye_n));
        CHECK(rules::valid_transformer_clock(0, WindingType::wye, WindingType::delta));
        CHECK(rules::valid_transformer_clock(1, WindingType::wye, WindingType::wye_n));
        CHECK_FALSE(rules::valid_transformer_clock(1, WindingType::wye, WindingType::delta));
        CHECK(rules::valid_transformer_clock(-1, WindingType::delta, WindingType::zigzag));
    }

    SUBCASE("fault phases match fault type") {
        CHECK_FALSE(rules::valid_fault_phase(FaultType::three_phase, FaultPhase::abc));
        CHECK(rules::valid_fault_phase(FaultType::three_phase, FaultPhase::a));
        CHECK_FALSE(rules::valid_fault_phase(FaultType::single_phase_to_ground, FaultPhase::c));
        CHECK(rules::valid_fault_phase(FaultType::single_phase_to_ground, FaultPhase::ab));
        CHECK_FALSE(rules::valid_fault_phase(FaultType::two_phase, FaultPhase::ab));
        CHECK(rules::valid_fault_phase(FaultType::two_phase, FaultPhase::abc));
        CHECK_FALSE(rules::valid_fault_phase(FaultType::two_phase_to_ground, FaultPhase::default_value));
        CHECK(rules::valid_fault_phase(FaultType::nan, FaultPhase::nan));
    }

    SUBCASE("multi-field value rules follow phase-wise semantics") {
        using AsymValue = power_grid_model::RealValue<asymmetric_t>;

        CHECK(rules::not_both_zero(0.0, 0.0));
        CHECK_FALSE(rules::not_both_zero(0.0, 1.0));
        CHECK(rules::not_both_zero(AsymValue{0.0, 1.0, 2.0}, AsymValue{0.0, 3.0, 4.0}));
        CHECK_FALSE(rules::not_both_zero(AsymValue{0.0, 1.0, 2.0}, AsymValue{1.0, 0.0, 4.0}));

        CHECK(rules::not_two_values_equal(ID{4}, ID{4}));
        CHECK_FALSE(rules::not_two_values_equal(ID{4}, ID{5}));
        CHECK(rules::not_two_values_equal(AsymValue{1.0, 2.0, 3.0}, AsymValue{1.0, 4.0, 5.0}));
    }

    SUBCASE("missing-group rules distinguish complete, partial, and absent groups") {
        CHECK_FALSE(rules::no_strict_subset_missing(1.0, 2.0, 3.0));
        CHECK_FALSE(
            rules::no_strict_subset_missing(power_grid_model::nan, power_grid_model::nan, power_grid_model::nan));
        CHECK(rules::no_strict_subset_missing(1.0, power_grid_model::nan, 3.0));

        CHECK(rules::not_all_missing(power_grid_model::nan, power_grid_model::nan, power_grid_model::nan));
        CHECK_FALSE(rules::not_all_missing(1.0, power_grid_model::nan, power_grid_model::nan));

        auto const partial = RealValue<asymmetric_t>{1.0, power_grid_model::nan, 3.0};
        CHECK(rules::no_strict_subset_missing(partial, RealValue<asymmetric_t>{1.0, 2.0, 3.0}));
        CHECK(rules::not_all_missing(partial,
                                     RealValue<asymmetric_t>{power_grid_model::nan, 2.0, power_grid_model::nan}));
    }

    SUBCASE("power sigma pairs require matching presence for every phase") {
        CHECK_FALSE(rules::valid_pq_sigma(1.0, 2.0));
        CHECK_FALSE(rules::valid_pq_sigma(power_grid_model::nan, power_grid_model::nan));
        CHECK(rules::valid_pq_sigma(1.0, power_grid_model::nan));

        using AsymValue = power_grid_model::RealValue<asymmetric_t>;
        CHECK_FALSE(rules::valid_pq_sigma(AsymValue{1.0, 2.0, 3.0}, AsymValue{4.0, 5.0, 6.0}));
        CHECK_FALSE(
            rules::valid_pq_sigma(AsymValue{power_grid_model::nan, power_grid_model::nan, power_grid_model::nan},
                                  AsymValue{power_grid_model::nan, power_grid_model::nan, power_grid_model::nan}));
        CHECK(rules::valid_pq_sigma(AsymValue{1.0, power_grid_model::nan, 3.0},
                                    AsymValue{1.0, power_grid_model::nan, 3.0}));
        CHECK(rules::valid_pq_sigma(AsymValue{1.0, power_grid_model::nan, 3.0},
                                    AsymValue{1.0, 2.0, power_grid_model::nan}));
    }
}
