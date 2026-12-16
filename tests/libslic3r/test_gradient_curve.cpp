#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "libslic3r/GradientCurve.hpp"

using namespace Slic3r;
using Catch::Matchers::WithinAbs;

TEST_CASE("Native gradient curves retain Hermite tangents and custom stops", "[gradient][native]")
{
    const auto smooth = parse_gradient_curve("0,0.8,0,0|1,0.2,0,0");
    REQUIRE_THAT(sample_gradient_curve(smooth, 0.25), WithinAbs(0.70625, 1e-12));
    REQUIRE_THAT(sample_gradient_curve(smooth, 0.75), WithinAbs(0.29375, 1e-12));
    const auto custom = parse_gradient_curve("0,0.8,0,0|0.4,0.35,0,0|1,0.2,0,0");
    REQUIRE_THAT(sample_gradient_curve(custom, 0.2), WithinAbs(0.575, 1e-12));
    REQUIRE_THAT(sample_gradient_curve(custom, 0.7), WithinAbs(0.275, 1e-12));
    REQUIRE(parse_gradient_curve(serialize_gradient_curve(custom)) == custom);
    REQUIRE(parse_gradient_curve(serialize_gradient_curve(custom, ':'), ':') == custom);
    const auto defaults = parse_gradient_curve("0,0.8,nan,|1,0.2,,nan");
    REQUIRE_THAT(sample_gradient_curve(defaults, 0.25), WithinAbs(0.65, 1e-12));
    REQUIRE_THAT(sample_gradient_curve(defaults, -1), WithinAbs(0.8, 1e-12));
    REQUIRE_THAT(sample_gradient_curve(defaults, 2), WithinAbs(0.2, 1e-12));
}

TEST_CASE("Generated native curves meet anchors and remain within segment bounds", "[gradient][native]")
{
    for (double a : {0.1, 0.4, 0.8, 0.9})
        for (double b : {0.1, 0.35, 0.7, 0.9})
            for (double c : {0.1, 0.2, 0.6, 0.9}) {
                const GradientCurve curve{{{0., a, 0., 0.}, {0.4, b, 0., 0.}, {1., c, 0., 0.}}};
                for (const auto& point : curve.points)
                    REQUIRE_THAT(sample_gradient_curve(curve, point.x), WithinAbs(point.y, 1e-12));
                for (int index = 0; index <= 100; ++index) {
                    const double t    = index / 100.;
                    const double low  = t <= 0.4 ? std::min(a, b) : std::min(b, c);
                    const double high = t <= 0.4 ? std::max(a, b) : std::max(b, c);
                    REQUIRE(sample_gradient_curve(curve, t) >= low - 1e-12);
                    REQUIRE(sample_gradient_curve(curve, t) <= high + 1e-12);
                }
            }
}

TEST_CASE("Invalid native curve payloads fail instead of becoming linear", "[gradient][native]")
{
    for (const auto* text : {"0,0.8", "0,0.8|0,0.2", "nan,0.8|1,0.2", "0,0.8,garbage,0|1,0.2", "0,0.8|"})
        REQUIRE_THROWS_AS(parse_gradient_curve(text), std::invalid_argument);
}
