#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <cmath>

#include "sim2026/statistics.hpp"

using namespace sim2026;

TEST_CASE("student_t_quantile matches known table values") {
    CHECK(student_t_quantile(0.95, 1) == Catch::Approx(12.706).epsilon(0.01));
    // Legacy table had 2.75 at df=17; the computed value is ~2.57.
    CHECK(student_t_quantile(0.98, 17) == Catch::Approx(2.57).epsilon(0.01));
    CHECK(student_t_quantile(0.95, 10000) == Catch::Approx(1.960).epsilon(0.005));
    CHECK(student_t_quantile(0.95, 10) == Catch::Approx(2.228).epsilon(0.01));
}

TEST_CASE("student_t_quantile validates its arguments") {
    REQUIRE_THROWS_AS(student_t_quantile(0.95, 0), std::invalid_argument);
    REQUIRE_THROWS_AS(student_t_quantile(1.5, 10), std::invalid_argument);
    REQUIRE_THROWS_AS(student_t_quantile(0.0, 10), std::invalid_argument);
}

TEST_CASE("RunningStats computes mean and sample variance with Welford") {
    RunningStats stats;
    for (double v : {1.0, 2.0, 3.0, 4.0}) {
        stats.add(v);
    }
    REQUIRE(stats.count() == 4);
    CHECK(stats.mean() == Catch::Approx(2.5).epsilon(1e-12));
    CHECK(stats.sample_variance() == Catch::Approx(5.0 / 3.0).epsilon(1e-12));
    CHECK(stats.sample_stddev() == Catch::Approx(std::sqrt(5.0 / 3.0)).epsilon(1e-12));
}

TEST_CASE("RunningStats half_width needs at least two samples") {
    RunningStats stats;
    REQUIRE(std::isnan(stats.half_width()));
    stats.add(1.0);
    REQUIRE(std::isnan(stats.half_width()));
    stats.add(3.0);
    REQUIRE(std::isfinite(stats.half_width()));
    REQUIRE(stats.half_width() > 0.0);
    REQUIRE(stats.sample_variance() > 0.0);
}

TEST_CASE("RunningStats snapshot is empty before any sample") {
    RunningStats stats;
    const auto snap = stats.snapshot();
    REQUIRE(snap.n == 0);
    REQUIRE(snap.mean == 0.0);
}
