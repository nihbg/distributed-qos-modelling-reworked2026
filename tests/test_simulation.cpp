#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "sim2026/simulation.hpp"

using namespace sim2026;

namespace {
ScenarioConfig scaled_config() {
    ScenarioConfig config;
    config.chat1.rate = 12.5;
    config.chat2.rate = 1.5;
    config.local_cl.rate = 0.4; // four generators; 16000-bit requests cost 32 ms of ORB marshaling
    config.local_orb.rate = 10.0;
    config.local_cs1.rate = 8.0;
    config.local_cs2.rate = 16.0;
    config.max_events_per_point = 2000000;
    config.batches.max_events = 2000000;
    config.batches.relative_tolerance = 0.10; // test config only; production default stays 0.05
    return config;
}
} // namespace

TEST_CASE("Simulation runs the legacy topology to a stopping reason") {
    Simulation simulation(scaled_config(), 12.5, 200.0);
    simulation.run();

    REQUIRE(simulation.chat_stats().stop_reason() != StopReason::Running);
    const auto snapshot = simulation.chat_stats().snapshot();
    REQUIRE(snapshot.n > 0);
    REQUIRE(std::isfinite(snapshot.mean));
    REQUIRE(snapshot.mean > 0.001); // fixed delays alone are ~4.3 ms
    REQUIRE(snapshot.mean < 0.05);
}

TEST_CASE("Simulation is deterministic for the same seed") {
    Simulation first(scaled_config(), 12.5, 200.0);
    first.run();
    Simulation second(scaled_config(), 12.5, 200.0);
    second.run();

    REQUIRE(first.chat_stats().stop_reason() == second.chat_stats().stop_reason());
    REQUIRE(first.chat_stats().snapshot().mean == second.chat_stats().snapshot().mean);
    REQUIRE(first.chat_stats().snapshot().n == second.chat_stats().snapshot().n);
}

TEST_CASE("Simulation validates the chat1 override") {
    REQUIRE_THROWS_AS(Simulation(scaled_config(), 0.0, 200.0), std::invalid_argument);
    REQUIRE_THROWS_AS(Simulation(scaled_config(), 12.5, 0.0), std::invalid_argument);
}
