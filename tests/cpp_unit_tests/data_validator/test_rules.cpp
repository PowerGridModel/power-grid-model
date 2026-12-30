// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include <power_grid_model/validation/rules.hpp>

#include <power_grid_model/auxiliary/dataset.hpp>
#include <power_grid_model/auxiliary/meta_data.hpp>
#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/enum.hpp>
#include <power_grid_model/common/three_phase_tensor.hpp>
#include <power_grid_model/validation/context.hpp>
#include <power_grid_model/validation/issues.hpp>

#include <doctest/doctest.h>

#include <array>
#include <limits>
#include <span>
#include <string>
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
static_assert(rule_c<LessThanOne, double>);
static_assert(rule_c<BetweenZeroAndOne, double>);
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

static_assert(rule_c<AssociatedControlSide, ControlSide, ID>);
static_assert(rule_c<NotBothZero, double, double>);
static_assert(rule_c<GreaterOrEqual, double, double>);
static_assert(rule_c<GreaterOrEqualRatio, double, double, double>);
static_assert(rule_c<TransformerClock, IntS, WindingType, WindingType>);
static_assert(rule_c<FaultPhase, FaultType, power_grid_model::FaultPhase>);
static_assert(rule_c<PowerSigmaAlternative, double, double, double>);
static_assert(rule_c<PQSigmaPair, double, double>);
static_assert(rule_c<EffectiveGreaterOrEqualRatio, double, double, double, double, double>);
static_assert(rule_c<TapPositionInRange, IntS, IntS, IntS, IntS>);
static_assert(rule_c<TapNominalInRange, IntS, IntS, IntS>);
static_assert(rule_c<CurrentSensorTerminal, MeasuredTerminalType>);

} // namespace
} // namespace validation::rules
} // namespace power_grid_model

namespace {
using namespace power_grid_model;
using namespace power_grid_model::validation;

template <class Rule, class Values, class Ids>
void check_unary_rule(Rule const& rule, Values const& values, Ids const& ids, std::vector<ID> const& invalid_ids) {
    REQUIRE(values.size() == ids.size());

    Issues issues;
    rules::apply(rule, values, ids, "test", "value", issues);
    if (invalid_ids.empty()) {
        CHECK(issues.empty());
        return;
    }

    REQUIRE(issues.size() == 1);
    CHECK(issues.front().rule == Rule::code);
    CHECK(issues.front().component == "test");
    CHECK(issues.front().fields == std::vector<std::string>{"value"});
    CHECK(issues.front().ids == invalid_ids);
}

} // namespace

TEST_CASE("Unary value rules map values to issues") {
    constexpr double nan = power_grid_model::nan;

    SUBCASE("required reports each missing scalar type") {
        constexpr std::array ids{ID{1}, ID{2}};

        Issues issues;
        rules::apply(rules::is_required, std::array{nan, 1.0}, ids, "test", "floating", issues);
        rules::apply(rules::is_required, std::array{na_IntID, ID{4}}, ids, "test", "id", issues);
        rules::apply(rules::is_required, std::array{na_IntS, IntS{1}}, ids, "test", "status", issues);

        REQUIRE(issues.size() == 3);
        CHECK(issues[0].rule == RuleCode::missing_value);
        CHECK(issues[0].fields == std::vector<std::string>{"floating"});
        CHECK(issues[0].ids == std::vector<ID>{1});
        CHECK(issues[1].fields == std::vector<std::string>{"id"});
        CHECK(issues[1].ids == std::vector<ID>{1});
        CHECK(issues[2].fields == std::vector<std::string>{"status"});
        CHECK(issues[2].ids == std::vector<ID>{1});
    }

    SUBCASE("required supports empty ranges and standard containers") {
        constexpr std::array<double, 0> no_values{};
        constexpr std::array<ID, 0> no_ids{};
        check_unary_rule(rules::is_required, no_values, no_ids, {});

        std::vector<double> const values{2.0, nan, 3.0};
        std::vector<ID> const ids{7, 8, 9};
        check_unary_rule(rules::is_required, values, ids, {8});
    }

    SUBCASE("finite distinguishes infinities from NaN and finite values") {
        constexpr double inf = std::numeric_limits<double>::infinity();
        constexpr std::array values{inf, -inf, nan, 5.0};
        constexpr std::array ids{ID{1}, ID{2}, ID{3}, ID{4}};
        check_unary_rule(rules::is_finite, values, ids, {1, 2});
    }

    SUBCASE("finite checks every asymmetric phase") {
        using AsymValue = RealValue<asymmetric_t>;
        constexpr double inf = std::numeric_limits<double>::infinity();
        std::array const values{
            AsymValue{inf, 0, 0},   AsymValue{-inf, 0, 0},   AsymValue{nan, 0, 0},    AsymValue{5.0, 0, 0},
            AsymValue{0, inf, 0},   AsymValue{0, -inf, 0},   AsymValue{0, nan, 0},    AsymValue{0, 5.0, 0},
            AsymValue{0, 0, inf},   AsymValue{0, 0, -inf},   AsymValue{0, 0, nan},    AsymValue{0, 0, 5.0},
            AsymValue{inf, inf, 0}, AsymValue{-inf, inf, 0}, AsymValue{0, inf, -inf}, AsymValue{inf, -inf, inf},
        };
        constexpr std::array ids{ID{1}, ID{2},  ID{3},  ID{4},  ID{5},  ID{6},  ID{7},  ID{8},
                                 ID{9}, ID{10}, ID{11}, ID{12}, ID{13}, ID{14}, ID{15}, ID{16}};
        check_unary_rule(rules::is_finite, values, ids, {1, 2, 5, 6, 9, 10, 13, 14, 15, 16});
    }

    SUBCASE("numeric lower and upper bounds preserve boundary semantics") {
        constexpr double inf = std::numeric_limits<double>::infinity();

        constexpr std::array positive_values{0.0, -0.0, -1.0, nan, inf};
        constexpr std::array positive_ids{ID{1}, ID{2}, ID{3}, ID{4}, ID{5}};
        check_unary_rule(rules::is_greater_than_zero, positive_values, positive_ids, {1, 2, 3});

        constexpr double below_one = 1.0 - std::numeric_limits<double>::epsilon();
        constexpr std::array upper_values{1.0, below_one, 2.0, 0.0, -0.0, -1.0, nan, inf};
        constexpr std::array upper_ids{ID{1}, ID{2}, ID{3}, ID{4}, ID{5}, ID{6}, ID{7}, ID{8}};
        check_unary_rule(rules::is_less_than_one, upper_values, upper_ids, {1, 3, 8});

        constexpr std::array range_values{0.0, -0.0, -1.0, 0.5, 1.0, inf, nan};
        constexpr std::array range_ids{ID{1}, ID{2}, ID{3}, ID{4}, ID{5}, ID{6}, ID{7}};
        check_unary_rule(rules::is_between_zero_and_one, range_values, range_ids, {1, 2, 3, 5, 6});

        constexpr std::array maximum_values{-inf, -1.0, 2.0, 2.5, nan, inf};
        constexpr std::array maximum_ids{ID{1}, ID{2}, ID{3}, ID{4}, ID{5}, ID{6}};
        check_unary_rule(rules::is_less_than_or_equal_to<2.0>, maximum_values, maximum_ids, {4, 6});

        constexpr std::array nonnegative_values{-inf, -1.0, -0.0, 0.0, nan, inf};
        constexpr std::array nonnegative_ids{ID{1}, ID{2}, ID{3}, ID{4}, ID{5}, ID{6}};
        check_unary_rule(rules::is_greater_than_or_equal_to_zero, nonnegative_values, nonnegative_ids, {1, 2});
    }

    SUBCASE("inclusive integer ranges include both boundaries") {
        constexpr std::array values{0, 1, -1, 2, -3, 3};
        constexpr std::array ids{ID{1}, ID{2}, ID{3}, ID{4}, ID{5}, ID{6}};
        check_unary_rule(rules::is_in_inclusive_range<-1, 2>, values, ids, {5, 6});
    }

    SUBCASE("boolean accepts only zero and one") {
        constexpr std::array values{IntS{0}, IntS{1}, IntS{2}, IntS{-1}, IntS{na_IntS}};
        constexpr std::array ids{ID{10}, ID{11}, ID{12}, ID{13}, ID{14}};
        check_unary_rule(rules::is_boolean, values, ids, {12, 13, 14});
    }

    SUBCASE("enum accepts valid values and regular missing sentinels") {
        using enum power_grid_model::TestEnum;
        constexpr std::array values{
            std::to_underlying(foo), std::to_underlying(bar), std::to_underlying(baz), IntS{2}, IntS{-1}, IntS{na_IntS},
        };
        constexpr std::array ids{ID{10}, ID{11}, ID{12}, ID{13}, ID{14}, ID{15}};
        check_unary_rule(rules::is_enum<power_grid_model::TestEnum>, values, ids, {13, 14});
    }

    SUBCASE("enum permits a declared NaN enum member") {
        using enum power_grid_model::TestEnumWithNan;
        constexpr std::array values{std::to_underlying(foo),
                                    std::to_underlying(bar),
                                    std::to_underlying(nan),
                                    IntS{2},
                                    IntS{-1},
                                    IntS{na_IntS}};
        constexpr std::array ids{ID{10}, ID{11}, ID{12}, ID{13}, ID{14}, ID{15}};
        check_unary_rule(rules::is_enum<power_grid_model::TestEnumWithNan>, values, ids, {13, 14});
    }

    SUBCASE("unique maps a failed insertion to the not-unique issue") {
        constexpr std::array values{true, false, true};
        constexpr std::array ids{ID{1}, ID{2}, ID{3}};
        check_unary_rule(rules::Unique{}, values, ids, {2});
    }
}

TEST_CASE("Reference validation rules resolve component context") {
    SUBCASE("valid id checks existence and component type") {
        using namespace std::string_view_literals;
        IDToComponentElementMap const id_map{{1, {.component_type = "node", .element_idx = 0}},
                                             {2, {.component_type = "source", .element_idx = 0}}};
        static constexpr std::array nodes{"node"sv};
        rules::ValidId const rule{.id_to_component_element_map = id_map, .ref_components = nodes};

        CHECK_FALSE(rule(1));
        CHECK(rule(2));
        CHECK(rule(3));
        CHECK(rule(na_IntID));
    }

    SUBCASE("filtered valid id only checks table entries") {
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

    SUBCASE("voltage regulators require referenced load/generation types to be const power") {
        IDToComponentElementMap const id_map{
            {1, {.component_type = "sym_load", .element_idx = 0}},
            {2, {.component_type = "asym_load", .element_idx = 0}},
            {3, {.component_type = "sym_gen", .element_idx = 0}},
            {4, {.component_type = "asym_gen", .element_idx = 0}},
            {5, {.component_type = "node", .element_idx = 0}},
        };
        std::array const types{LoadGenType::const_pq, LoadGenType::const_i, LoadGenType::const_y,
                               LoadGenType::const_pq};
        static constexpr meta_data::MetaAttribute type_attribute{
            .name = "type",
            .ctype = meta_data::ctype_v<LoadGenType>,
            .size = sizeof(LoadGenType),
            .component_size = sizeof(LoadGenType),
        };
        auto const make_view = [](LoadGenType const& value) {
            return meta_data::ConstAttributeView{.meta_attribute = &type_attribute,
                                                 .first = reinterpret_cast<char const*>(&value),
                                                 .stride = sizeof(LoadGenType),
                                                 .size = 1};
        };
        rules::ReferencedLoadGenType const rule{
            .id_to_component_element_map = &id_map,
            .type_attributes = {make_view(types[0]), make_view(types[1]), make_view(types[2]), make_view(types[3])}};

        CHECK_FALSE(rule(1));
        CHECK(rule(2));
        CHECK(rule(3));
        CHECK_FALSE(rule(4));
        CHECK_FALSE(rule(5));
        CHECK_FALSE(rule(6));

        rules::ReferencedLoadGenType const rule_with_omitted_type_attribute{.id_to_component_element_map = &id_map,
                                                                            .type_attributes = {}};
        CHECK_FALSE(rule_with_omitted_type_attribute(1));
    }

    SUBCASE("tap-regulator control side follows the referenced transformer type") {
        using namespace std::string_view_literals;
        IDToComponentElementMap const id_map{
            {1, {.component_type = "transformer", .element_idx = 0}},
            {2, {.component_type = "three_winding_transformer", .element_idx = 0}},
            {3, {.component_type = "source", .element_idx = 0}},
        };
        static constexpr std::array transformer_sides{ControlSide::from, ControlSide::to};
        static constexpr std::array three_winding_transformer_sides{ControlSide::side_1, ControlSide::side_2,
                                                                    ControlSide::side_3};
        using ControlSidesTableEntry = std::pair<std::string_view, std::span<ControlSide const>>;
        static constexpr std::array table{
            ControlSidesTableEntry{"transformer"sv, transformer_sides},
            ControlSidesTableEntry{"three_winding_transformer"sv, three_winding_transformer_sides},
        };
        rules::AssociatedControlSide const rule{.id_to_component_element_map = id_map,
                                                .component_to_control_sides = table};

        CHECK_FALSE(rule(ControlSide::from, 1));
        CHECK_FALSE(rule(ControlSide::to, 1));
        CHECK(rule(ControlSide::side_3, 1));
        CHECK_FALSE(rule(ControlSide::side_1, 2));
        CHECK_FALSE(rule(ControlSide::side_2, 2));
        CHECK_FALSE(rule(ControlSide::side_3, 2));
        CHECK_FALSE(rule(ControlSide::side_3, 3));
        CHECK_FALSE(rule(ControlSide::side_3, 4));
    }

    SUBCASE("current sensors support branch terminal types only") {
        using enum MeasuredTerminalType;
        for (MeasuredTerminalType const terminal : {branch_from, branch_to, branch3_1, branch3_2, branch3_3}) {
            CHECK_FALSE(rules::supported_current_sensor_terminal(terminal));
        }
        CHECK(rules::supported_current_sensor_terminal(node));
        CHECK(rules::supported_current_sensor_terminal(source));
        CHECK(rules::supported_current_sensor_terminal(load));
        CHECK_FALSE(rules::supported_current_sensor_terminal(static_cast<MeasuredTerminalType>(na_IntS)));
    }
}

TEST_CASE("Direct comparison and domain rules") {
    constexpr double nan = power_grid_model::nan;

    SUBCASE("dynamic field and ratio comparisons preserve missing-value behavior") {
        CHECK_FALSE(rules::is_greater_or_equal(3.0, 2.0));
        CHECK(rules::is_greater_or_equal(1.0, 2.0));
        CHECK_FALSE(rules::is_greater_or_equal(nan, 2.0));
        CHECK(rules::is_greater_or_equal_ratio(0.01, 2.0, 100.0));
        CHECK_FALSE(rules::is_greater_or_equal_ratio(0.02, 2.0, 100.0));
        CHECK_FALSE(rules::is_greater_or_equal_ratio(0.01, nan, 100.0));
    }

    SUBCASE("effective endpoint ratios use defaults only for missing endpoints") {
        CHECK_FALSE(rules::effective_is_greater_or_equal_ratio(nan, nan, 0.04, 4.0, 100.0));
        CHECK(rules::effective_is_greater_or_equal_ratio(0.02, 4.0, 0.04, 4.0, 100.0));
        CHECK_FALSE(rules::effective_is_greater_or_equal_ratio(0.04, 4.0, 0.02, 8.0, 100.0));
        CHECK(rules::effective_is_greater_or_equal_ratio(nan, 6.0, 0.04, 4.0, 100.0));
        CHECK(rules::effective_is_greater_or_equal_ratio(0.02, nan, 0.04, 4.0, 100.0));
    }

    SUBCASE("transformer clocks follow winding parity") {
        struct Case {
            IntS clock;
            WindingType from;
            WindingType to;
            bool invalid;
        };
        constexpr std::array cases{
            Case{.clock = 0, .from = WindingType::wye, .to = WindingType::wye_n, .invalid = false},
            Case{.clock = 0, .from = WindingType::wye, .to = WindingType::delta, .invalid = true},
            Case{.clock = 1, .from = WindingType::wye, .to = WindingType::wye_n, .invalid = true},
            Case{.clock = 1, .from = WindingType::wye, .to = WindingType::delta, .invalid = false},
            Case{.clock = -1, .from = WindingType::delta, .to = WindingType::zigzag, .invalid = true},
        };
        for (auto const& [clock, from, to, invalid] : cases) {
            CAPTURE(clock);
            CHECK(rules::valid_transformer_clock(clock, from, to) == invalid);
        }
    }

    SUBCASE("fault phases match fault type") {
        struct Case {
            FaultType type;
            FaultPhase phase;
            bool invalid;
        };
        constexpr std::array cases{
            Case{.type = FaultType::three_phase, .phase = FaultPhase::abc, .invalid = false},
            Case{.type = FaultType::three_phase, .phase = FaultPhase::a, .invalid = true},
            Case{.type = FaultType::single_phase_to_ground, .phase = FaultPhase::c, .invalid = false},
            Case{.type = FaultType::single_phase_to_ground, .phase = FaultPhase::ab, .invalid = true},
            Case{.type = FaultType::two_phase, .phase = FaultPhase::ab, .invalid = false},
            Case{.type = FaultType::two_phase, .phase = FaultPhase::abc, .invalid = true},
            Case{.type = FaultType::two_phase_to_ground, .phase = FaultPhase::default_value, .invalid = false},
            Case{.type = FaultType::nan, .phase = FaultPhase::nan, .invalid = true},
        };
        for (auto const& [type, phase, invalid] : cases) {
            CHECK(rules::valid_fault_phase(type, phase) == invalid);
        }
    }

    SUBCASE("tap position and nominal values resolve default zero") {
        constexpr IntS nan = na_IntS;

        CHECK_FALSE(rules::valid_tap_position(1, 0, 2, 0));
        CHECK(rules::valid_tap_position(3, 0, 2, 0));
        CHECK_FALSE(rules::valid_tap_position(nan, -1, 1, 0));
        CHECK(rules::valid_tap_position(nan, 1, 2, 0));
        CHECK_FALSE(rules::valid_tap_position(nan, 0, 2, nan));
        CHECK_FALSE(rules::valid_tap_position(1, nan, 2, 0));

        CHECK_FALSE(rules::valid_tap_nominal(0, 0, 2));
        CHECK_FALSE(rules::valid_tap_nominal(2, 0, 2));
        CHECK(rules::valid_tap_nominal(3, 0, 2));
        CHECK(rules::valid_tap_nominal(nan, 1, 2));
        CHECK_FALSE(rules::valid_tap_nominal(nan, -1, 1));
        CHECK_FALSE(rules::valid_tap_nominal(1, nan, 2));
        CHECK_FALSE(rules::valid_tap_nominal(1, 0, nan));
    }
}

TEST_CASE("Multi-field presence and phase rules") {
    constexpr double nan = power_grid_model::nan;

    SUBCASE("not-both-zero and same-value use phase-wise equality") {
        using AsymValue = RealValue<asymmetric_t>;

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
        CHECK_FALSE(rules::no_strict_subset_missing(nan, nan, nan));
        CHECK(rules::no_strict_subset_missing(1.0, nan, 3.0));

        CHECK(rules::not_all_missing(nan, nan, nan));
        CHECK_FALSE(rules::not_all_missing(1.0, nan, nan));

        auto const partial = RealValue<asymmetric_t>{1.0, nan, 3.0};
        CHECK(rules::no_strict_subset_missing(partial, RealValue<asymmetric_t>{1.0, 2.0, 3.0}));
        CHECK(rules::not_all_missing(partial, RealValue<asymmetric_t>{nan, 2.0, nan}));
    }

    SUBCASE("power sigma alternative requires one complete representation") {
        CHECK(rules::valid_power_sigma_alternative(nan, nan, nan));
        CHECK_FALSE(rules::valid_power_sigma_alternative(1.0, nan, nan));
        CHECK_FALSE(rules::valid_power_sigma_alternative(nan, 1.0, nan));
        CHECK_FALSE(rules::valid_power_sigma_alternative(nan, nan, 1.0));

        using AsymValue = RealValue<asymmetric_t>;
        AsymValue const missing{nan};
        CHECK(rules::valid_power_sigma_alternative(nan, missing, missing));
        CHECK_FALSE(rules::valid_power_sigma_alternative(nan, AsymValue{1.0, nan, nan}, missing));
    }

    SUBCASE("power sigma pairs require matching presence for every phase") {
        CHECK_FALSE(rules::valid_pq_sigma(1.0, 2.0));
        CHECK_FALSE(rules::valid_pq_sigma(nan, nan));
        CHECK(rules::valid_pq_sigma(1.0, nan));

        using AsymValue = RealValue<asymmetric_t>;
        CHECK_FALSE(rules::valid_pq_sigma(AsymValue{1.0, 2.0, 3.0}, AsymValue{4.0, 5.0, 6.0}));
        CHECK_FALSE(rules::valid_pq_sigma(AsymValue{nan}, AsymValue{nan}));
        CHECK(rules::valid_pq_sigma(AsymValue{1.0, nan, 3.0}, AsymValue{1.0, nan, 3.0}));
        CHECK(rules::valid_pq_sigma(AsymValue{1.0, nan, 3.0}, AsymValue{1.0, 2.0, nan}));
    }
}
