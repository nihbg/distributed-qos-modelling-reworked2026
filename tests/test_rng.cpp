#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <vector>

#include "sim2026/rng.hpp"

using namespace sim2026;

TEST_CASE("MtRng is deterministic for the same seed") {
    MtRng a(42), b(42);
    for (int i = 0; i < 100; ++i) {
        REQUIRE(a.uniform() == b.uniform());
    }
}

TEST_CASE("MtRng differs across seeds") {
    MtRng a(42), b(43);
    REQUIRE(a.uniform() != b.uniform());
}

TEST_CASE("exponential mean matches the requested mean") {
    MtRng rng(1234);
    double sum = 0.0;
    constexpr int draws = 200000;
    for (int i = 0; i < draws; ++i) {
        sum += rng.exponential(0.5);
    }
    CHECK(sum / draws == Catch::Approx(0.5).epsilon(0.01));
}

TEST_CASE("geometric counts trials and has the expected mean") {
    MtRng rng(99);
    double sum = 0.0;
    constexpr int draws = 200000;
    for (int i = 0; i < draws; ++i) {
        auto trials = rng.geometric(0.5);
        REQUIRE(trials >= 1);
        sum += static_cast<double>(trials);
    }
    CHECK(sum / draws == Catch::Approx(2.0).epsilon(0.02));
}

TEST_CASE("Rng validates its parameters") {
    MtRng rng(1);
    REQUIRE_THROWS_AS(rng.exponential(0.0), std::invalid_argument);
    REQUIRE_THROWS_AS(rng.exponential(-1.0), std::invalid_argument);
    REQUIRE_THROWS_AS(rng.geometric(0.0), std::invalid_argument);
    REQUIRE_THROWS_AS(rng.geometric(1.5), std::invalid_argument);
}
