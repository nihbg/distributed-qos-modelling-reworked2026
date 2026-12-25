#include <catch2/catch_test_macros.hpp>

#include <string>

#include "sim2026/scenario.hpp"

using namespace sim2026;

namespace {
ScenarioConfig scaled_config() {
    ScenarioConfig config;
    config.chat1.rate = 12.5;
    config.chat2.rate = 1.5;
    config.local_cl.rate = 0.4;
    config.local_orb.rate = 10.0;
    config.local_cs1.rate = 8.0;
    config.local_cs2.rate = 16.0;
    config.max_events_per_point = 2000000;
    config.batches.max_events = 2000000;
    config.batches.relative_tolerance = 0.10; // test config only
    return config;
}
} // namespace

TEST_CASE("run_length_sweep visits 1, 201, 401, ... and reports finite means") {
    const auto results = run_length_sweep(scaled_config(), 42, 3);
    REQUIRE(results.size() == 3);
    REQUIRE(results[0].parameter == 1.0);
    REQUIRE(results[1].parameter == 201.0);
    REQUIRE(results[2].parameter == 401.0);
    for (const auto &result : results) {
        REQUIRE(std::isfinite(result.mean));
        REQUIRE(result.stop != StopReason::Running);
    }
}

TEST_CASE("run_length_sweep is deterministic for the same seed") {
    const auto first = run_length_sweep(scaled_config(), 42, 3);
    const auto second = run_length_sweep(scaled_config(), 42, 3);
    REQUIRE(to_csv(first) == to_csv(second));
}

TEST_CASE("run_lambda_sweep visits 1, 51, ...") {
    const auto results = run_lambda_sweep(scaled_config(), 42, 2);
    REQUIRE(results.size() == 2);
    REQUIRE(results[0].parameter == 1.0);
    REQUIRE(results[1].parameter == 51.0);
}

TEST_CASE("to_csv writes the header and stop-reason names") {
    const auto results = run_length_sweep(scaled_config(), 42, 3);
    const std::string csv = to_csv(results);
    REQUIRE(csv.rfind("parameter,mean,half_width,samples,batches,stop_reason\n", 0) == 0);
    REQUIRE((csv.find("Converged") != std::string::npos ||
             csv.find("MaxBatches") != std::string::npos ||
             csv.find("MaxEvents") != std::string::npos));
}
