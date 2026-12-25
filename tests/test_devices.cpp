#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "sim2026/devices.hpp"
#include "sim2026/event_queue.hpp"
#include "sim2026/rng.hpp"

using namespace sim2026;

namespace {
Request request_with_length(double length_bits) {
    Request request;
    request.length_bits = length_bits;
    return request;
}
} // namespace

TEST_CASE("CommLine with zero BER costs propagation plus transmission plus protocol") {
    EventQueue queue;
    MtRng rng(1);
    CommLine line("CL", queue, rng, 20000.0, 1e8, 100e6, 440e-6, 0.0, 0.0);
    const double expected = 20000.0 / 1e8 + 200.0 / 100e6 + 440e-6;
    CHECK(line.service_time(request_with_length(200.0), rng) == Catch::Approx(expected).epsilon(1e-12));
}

TEST_CASE("CommLine with errors retries and pays delay per error") {
    EventQueue queue;
    MtRng rng(7);
    CommLine line("CL", queue, rng, 20000.0, 1e8, 100e6, 440e-6, 0.5, 0.1);
    const double one_attempt = 20000.0 / 1e8 + 10.0 / 100e6 + 440e-6;
    // success probability per attempt is (1-0.5)^10 ~ 0.001, so many attempts.
    const double cost = line.service_time(request_with_length(10.0), rng);
    REQUIRE(cost >= one_attempt);
    REQUIRE(cost > one_attempt + 0.1); // at least one retry, hence delay_per_error
}

TEST_CASE("Orb with no fixed delay uses the decision delay") {
    EventQueue queue;
    MtRng rng(1);
    Orb orb("ORB", queue, rng, std::nullopt, 20e6, 2e-6, 1e-4, 1e-3, 0.0);
    const double expected = 1e-4 + 200.0 / 20e6 + 200.0 * 2e-6;
    CHECK(orb.service_time(request_with_length(200.0), rng) == Catch::Approx(expected).epsilon(1e-12));
}

TEST_CASE("Orb pays the farcall delay when farcall probability is one") {
    EventQueue queue;
    MtRng rng(1);
    Orb orb("ORB", queue, rng, std::nullopt, 20e6, 2e-6, 1e-4, 1e-3, 1.0);
    const double expected = 1e-4 + 200.0 / 20e6 + 200.0 * 2e-6 + 1e-3;
    CHECK(orb.service_time(request_with_length(200.0), rng) == Catch::Approx(expected).epsilon(1e-12));
}

TEST_CASE("CsServer uses an explicit fixed delay instead of the decision delay") {
    EventQueue queue;
    MtRng rng(1);
    CsServer server("CS", queue, rng, 0.25, 1e6, 2e-6, 1e-4, 1e-3, 0.0);
    const double expected = 0.25 + 200.0 / 1e6 + 200.0 * 2e-6;
    CHECK(server.service_time(request_with_length(200.0), rng) == Catch::Approx(expected).epsilon(1e-12));
}

TEST_CASE("Devices validate their parameters") {
    EventQueue queue;
    MtRng rng(1);
    REQUIRE_THROWS_AS(CommLine("CL", queue, rng, 20000.0, 1e8, 0.0, 440e-6, 0.0, 0.0),
                      std::invalid_argument);
    REQUIRE_THROWS_AS(CommLine("CL", queue, rng, 20000.0, 1e8, 100e6, 440e-6, 1.0, 0.0),
                      std::invalid_argument);
    REQUIRE_THROWS_AS(Orb("ORB", queue, rng, std::nullopt, 20e6, 2e-6, 1e-4, 1e-3, 1.5),
                      std::invalid_argument);
}
