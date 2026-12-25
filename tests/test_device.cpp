#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <vector>

#include "sim2026/device.hpp"
#include "sim2026/event_queue.hpp"
#include "sim2026/rng.hpp"
#include "sim2026/types.hpp"

using namespace sim2026;

namespace {
class TestDevice final : public Device {
public:
    using Device::Device;
    double service_time(const Request &, Rng &) const override { return 1.0; }
};

std::unique_ptr<Request> make_request(RequestFactory &factory, std::uint64_t length = 100) {
    return factory.make(RequestType::Chat1, static_cast<double>(length), 0.0);
}
} // namespace

TEST_CASE("Device completes a request after its service time") {
    EventQueue queue;
    MtRng rng(1);
    RequestFactory factory;
    TestDevice device("d1", queue, rng);

    std::vector<const Request *> seen;
    std::vector<Time> latencies;
    device.set_observer([&](const Request &request) {
        seen.push_back(&request);
        latencies.push_back(request.t_processed - request.t_created);
    });

    device.accept(make_request(factory));
    REQUIRE(device.busy());
    REQUIRE(queue.step());

    REQUIRE(seen.size() == 1);
    CHECK(latencies.front() == Catch::Approx(1.0).epsilon(1e-12));
    REQUIRE_FALSE(device.busy());
    REQUIRE(device.completed() == 1);
    CHECK(device.busy_time() == Catch::Approx(1.0).epsilon(1e-12));
}

TEST_CASE("Device drops arrivals when the queue is full") {
    EventQueue queue;
    MtRng rng(1);
    RequestFactory factory;
    TestDevice device("d1", queue, rng, 1);

    device.accept(make_request(factory)); // starts service (busy_)
    device.accept(make_request(factory)); // queued, fills queue (capacity 1)
    device.accept(make_request(factory)); // dropped
    REQUIRE(device.dropped() == 1);
}

TEST_CASE("Devices forward completed requests to their next device") {
    EventQueue queue;
    MtRng rng(1);
    RequestFactory factory;
    TestDevice first("first", queue, rng);
    TestDevice second("second", queue, rng);
    first.set_next(&second);

    std::vector<Time> second_latencies;
    second.set_observer([&](const Request &request) {
        second_latencies.push_back(request.t_processed - request.t_created);
    });

    first.accept(make_request(factory));
    REQUIRE(queue.step()); // first completes, forwards to second (service 1.0)
    REQUIRE(second.busy());
    REQUIRE(queue.step()); // second completes
    REQUIRE(second_latencies.size() == 1);
    CHECK(second_latencies.front() == Catch::Approx(2.0).epsilon(1e-12));
}

TEST_CASE("Device accumulates completed and busy_time over sequential requests") {
    EventQueue queue;
    MtRng rng(1);
    RequestFactory factory;
    TestDevice device("d1", queue, rng);

    device.accept(make_request(factory));
    REQUIRE(queue.step());
    device.accept(make_request(factory));
    REQUIRE(queue.step());

    REQUIRE(device.completed() == 2);
    CHECK(device.busy_time() == Catch::Approx(2.0).epsilon(1e-12));
}

TEST_CASE("LocalLoad requests are consumed by the first device, not forwarded") {
    EventQueue queue;
    MtRng rng(1);
    RequestFactory factory;
    TestDevice first("first", queue, rng);
    TestDevice second("second", queue, rng);
    first.set_next(&second);

    int second_completions = 0;
    second.set_observer([&](const Request &) { ++second_completions; });

    auto local = factory.make(RequestType::LocalLoad, 100.0, 0.0);
    first.accept(std::move(local));
    REQUIRE(queue.step()); // first completes; must not forward
    REQUIRE(second_completions == 0);
    REQUIRE_FALSE(second.busy());
}

TEST_CASE("Device validates max_queue") {
    EventQueue queue;
    MtRng rng(1);
    REQUIRE_THROWS_AS(TestDevice("d1", queue, rng, 0), std::invalid_argument);
}
