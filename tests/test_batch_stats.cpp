#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "sim2026/batch_stats.hpp"

using namespace sim2026;

namespace {
BatchConfig small_config() {
    BatchConfig config;
    config.batch_size = 2;
    config.skip = 2;
    config.min_batches = 2;
    config.max_batches = 10;
    config.relative_tolerance = 0.05;
    config.max_events = 100000;
    return config;
}
} // namespace

TEST_CASE("BatchStats contributes batch means, not batch standard deviations") {
    BatchStats stats(small_config());
    // Skip 2 samples, then two batches of {1, 3}: each batch mean is 2.0.
    // skip 2, batch 2, skip 2, batch 2
    for (double v : {1.0, 3.0, 1.0, 3.0, 1.0, 3.0, 1.0, 3.0}) {
        stats.add(v, 0);
    }
    REQUIRE(stats.batches() == 2);
    CHECK(stats.snapshot().mean == Catch::Approx(2.0).epsilon(1e-12));
}

TEST_CASE("BatchStats converges on constant input") {
    BatchStats stats(small_config());
    // skip 2, batch 2, skip 2, batch 2
    for (int i = 0; i < 2 + 2 + 2 + 2; ++i) {
        stats.add(2.0, 0);
    }
    REQUIRE(stats.stop_reason() == StopReason::Converged);
}

TEST_CASE("BatchStats reports MaxBatches") {
    auto config = small_config();
    config.max_batches = 1;
    BatchStats stats(config);
    for (double v : {1.0, 3.0, 1.0, 3.0}) {
        stats.add(v, 0);
    }
    REQUIRE(stats.stop_reason() == StopReason::MaxBatches);
}

TEST_CASE("BatchStats reports MaxEvents") {
    auto config = small_config();
    config.max_events = 10;
    BatchStats stats(config);
    stats.reset(100);
    stats.add(1.0, 111); // 11 events past the baseline
    REQUIRE(stats.stop_reason() == StopReason::MaxEvents);
}

TEST_CASE("BatchStats reports MaxEvents at exactly the cap") {
    auto config = small_config();
    config.max_events = 10;
    BatchStats stats(config);
    stats.reset(100);
    stats.add(1.0, 110); // exactly 10 events past the baseline
    REQUIRE(stats.stop_reason() == StopReason::MaxEvents);
}

TEST_CASE("BatchStats expire flags MaxEvents at the cap without a new sample") {
    auto config = small_config();
    config.max_events = 10;
    BatchStats stats(config);
    stats.reset(100);
    stats.expire(109);
    REQUIRE(stats.stop_reason() == StopReason::Running);
    stats.expire(110);
    REQUIRE(stats.stop_reason() == StopReason::MaxEvents);
}

TEST_CASE("BatchStats reset clears batches and re-baselines events") {
    BatchStats stats(small_config());
    for (double v : {1.0, 3.0, 1.0, 3.0}) {
        stats.add(v, 0);
    }
    REQUIRE(stats.batches() == 1);
    stats.reset(500);
    REQUIRE(stats.batches() == 0);
    REQUIRE(stats.stop_reason() == StopReason::Running);
    REQUIRE(stats.samples() == 0);
}

TEST_CASE("BatchConfig is validated") {
    auto config = small_config();
    config.batch_size = 1;
    REQUIRE_THROWS_AS(BatchStats(config), std::invalid_argument);
    config = small_config();
    config.relative_tolerance = 1.5;
    REQUIRE_THROWS_AS(BatchStats(config), std::invalid_argument);
}
