// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#include <power_grid_model/common/exception.hpp>
#include <power_grid_model/component/node.hpp>

#include <power_grid_model/auxiliary/update.hpp>
#include <power_grid_model/common/common.hpp>
#include <power_grid_model/common/enum.hpp>
#include <power_grid_model/component/component.hpp>

#include <cmath>
#include <complex>

#include <doctest/doctest.h>

namespace power_grid_model {

TEST_CASE("Test node") {
    Node const node{{.id = 1, .u_rated = 10.0e3}};
    CHECK(node.math_model_type() == ComponentType::node);
    CHECK(node.u_rated() == 10.0e3);

    auto sym_res = node.get_output<symmetric_t>(1.0, 2.0);
    CHECK(sym_res.u == 10.0e3);
    CHECK(sym_res.u_angle == 0.0);
    CHECK(sym_res.u_pu == 1.0);
    CHECK(sym_res.p == 2.0e6);
    CHECK(sym_res.q == 0.0);
    CHECK(sym_res.id == 1);

    ComplexValue<asymmetric_t> u;
    ComplexValue<asymmetric_t> s;
    u << 1.0, a2, a;
    s << 0.0, DoubleComplex(2.1, 2.2), DoubleComplex(3.1, 3.2);
    DoubleComplex const u_sym = 1.0;
    auto asym_res = node.get_output<asymmetric_t>(u, s);
    CHECK(asym_res.u(1) == doctest::Approx(10.0e3 / sqrt3));
    CHECK(asym_res.u_angle(2) == doctest::Approx(-deg_240 + 2 * pi));
    CHECK(asym_res.u_pu(0) == doctest::Approx(1.0));
    CHECK(asym_res.p(1) == doctest::Approx(2.1e6 / 3.0));
    CHECK(asym_res.q(2) == doctest::Approx(3.2e6 / 3.0));

    auto sym_sc_res = node.get_sc_output(u_sym);
    auto asym_sc_res = node.get_sc_output(u);
    CHECK(asym_sc_res.u(1) == doctest::Approx(10.0e3 / sqrt3));
    CHECK(asym_sc_res.u_angle(2) == doctest::Approx(-deg_240 + 2 * pi));
    CHECK(asym_sc_res.u_pu(0) == doctest::Approx(1.0));
    CHECK(sym_sc_res.u(1) == doctest::Approx(asym_sc_res.u(1)));
    CHECK(sym_sc_res.u_angle(2) == doctest::Approx(asym_sc_res.u_angle(2)));
    CHECK(sym_sc_res.u_pu(0) == doctest::Approx(asym_sc_res.u_pu(0)));

    // not energized
    asym_res = node.get_null_output<asymmetric_t>();
    CHECK(asym_res.u(0) == 0.0);
    CHECK(asym_res.p(1) == 0.0);
    CHECK(asym_res.q(2) == 0.0);
    CHECK(!asym_res.energized);

    auto sc_res_null = node.get_null_sc_output();
    CHECK(sc_res_null.u(1) == 0.0);
    CHECK(sc_res_null.u_pu(2) == 0.0);
    CHECK(sc_res_null.u_angle(0) == 0.0);
    CHECK(!sc_res_null.energized);

    SUBCASE("Test energized function") {
        CHECK(node.energized(true));
        CHECK(!node.energized(false));
    }

    SUBCASE("Test initial voltage") {
        CHECK(!node.initial_voltage().has_value());

        Node const node_with_start{{.id = 2, .u_rated = 10.0e3, .u_pu = 1.05, .u_angle = -0.2}};
        auto const initial_voltage = node_with_start.initial_voltage();
        REQUIRE(initial_voltage.has_value());
        CHECK(initial_voltage->real() == doctest::Approx(std::polar(1.05, -0.2).real()));
        CHECK(initial_voltage->imag() == doctest::Approx(std::polar(1.05, -0.2).imag()));

        Node const invalid_node{{.id = 3, .u_rated = 10.0e3, .u_pu = 1.0}};
        CHECK_THROWS_AS(invalid_node.initial_voltage(), InvalidArguments);
    }

    SUBCASE("Test node update") {
        Node updated_node{{.id = 4, .u_rated = 10.0e3, .u_pu = 1.02, .u_angle = 0.1}};
        NodeUpdate const update_data{.id = 4, .u_pu = 1.1};
        UpdateChange const update_change = updated_node.update(update_data);
        CHECK(update_change.topo == false);
        CHECK(update_change.param == false);
        auto const initial_voltage = updated_node.initial_voltage();
        REQUIRE(initial_voltage.has_value());
        CHECK(std::abs(*initial_voltage - std::polar(1.1, 0.1)) < 1e-12);

        Node invalid_node{{.id = 5, .u_rated = 10.0e3}};
        invalid_node.update(NodeUpdate{.id = 5, .u_pu = 1.0});
        CHECK_THROWS_AS(invalid_node.initial_voltage(), InvalidArguments);
    }

    SUBCASE("Test update inverse") {
        Node updated_node{{.id = 4, .u_rated = 10.0e3, .u_pu = 1.02, .u_angle = 0.1}};
        NodeUpdate const update_data{.id = 4, .u_pu = 1.1, .u_angle = -0.2};
        auto const inv = updated_node.inverse(update_data);
        CHECK(inv.id == update_data.id);
        CHECK(inv.u_pu == doctest::Approx(1.02));
        CHECK(inv.u_angle == doctest::Approx(0.1));

        updated_node.update(update_data);
        updated_node.update(inv);
        auto const initial_voltage = updated_node.initial_voltage();
        REQUIRE(initial_voltage.has_value());
        CHECK(std::abs(*initial_voltage - std::polar(1.02, 0.1)) < 1e-12);
    }
}

} // namespace power_grid_model
