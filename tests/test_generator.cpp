#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <vector>

#include "sim2026/device.hpp"
#include "sim2026/event_queue.hpp"
#include "sim2026/generator.hpp"
#include "sim2026/rng.hpp"
#include "sim2026/types.hpp"

using namespace sim2026;

namespace {
class CollectingDevice final : public Device {
public:
    using Device::Device;
    double service_time(const Request &, Rng &) const override { return 0.0; }
    std::vector<std::uint64_t> ids;
    std::vector<double> lengths;

    void note(const Request &request) {
        ids.push_back(request.id);
        lengths.push_back(request.length_bits);
    }
};

} // namespace

TEST_CASE("RequestGenerator produces increasing ids and positive lengths") {
    EventQueue queue;
    MtRng rng(42);
    RequestFactory factory;
    CollectingDevice sink("sink", queue, rng);
    sink.set_observer([&](const Request &request) {
        sink.note(request);
        // Observer sees completion; record ids/lengths there.
    });

    RequestGenerator generator(queue, rng, factory, sink, RequestType::Chat1, 100.0, 200.0);
    generator.start();
    queue.run_until([&] { return sink.ids.size() >= 100; }, 1000);

    REQUIRE(sink.ids.size() == 100);
    for (std::size_t i = 1; i < sink.ids.size(); ++i) {
        REQUIRE(sink.ids[i] > sink.ids[i - 1]);
    }
    for (double length : sink.lengths) {
        REQUIRE(length > 0.0);
    }
}

TEST_CASE("RequestGenerator mean length follows set_mean_length") {
    EventQueue queue;
    MtRng rng(7);
    RequestFactory factory;
    CollectingDevice sink("sink", queue, rng);
    sink.set_observer([&](const Request &request) { sink.note(request); });

    RequestGenerator generator(queue, rng, factory, sink, RequestType::Chat1, 100.0, 200.0);
    generator.set_mean_length(1000.0);
    generator.start();
    queue.run_until([] { return false; }, 200);

    double sum = 0.0;
    for (double length : sink.lengths) {
        sum += length;
    }
    CHECK(sum / static_cast<double>(sink.lengths.size()) ==
          Catch::Approx(1000.0).epsilon(0.15));
}

TEST_CASE("RequestGenerator validates its parameters") {
    EventQueue queue;
    MtRng rng(1);
    RequestFactory factory;
    CollectingDevice sink("sink", queue, rng);
    REQUIRE_THROWS_AS(RequestGenerator(queue, rng, factory, sink, RequestType::Chat1, 0.0, 200.0),
                      std::invalid_argument);
    RequestGenerator generator(queue, rng, factory, sink, RequestType::Chat1, 100.0, 200.0);
    REQUIRE_THROWS_AS(generator.set_rate(0.0), std::invalid_argument);
    REQUIRE_THROWS_AS(generator.set_mean_length(-1.0), std::invalid_argument);
}

TEST_CASE("Different generator seeds give different first arrival times") {
    EventQueue queue1;
    MtRng rng1(11);
    RequestFactory factory1;
    CollectingDevice sink1("sink", queue1, rng1);
    RequestGenerator generator1(queue1, rng1, factory1, sink1, RequestType::Chat1, 100.0, 200.0);
    generator1.start();

    EventQueue queue2;
    MtRng rng2(22);
    RequestFactory factory2;
    CollectingDevice sink2("sink", queue2, rng2);
    RequestGenerator generator2(queue2, rng2, factory2, sink2, RequestType::Chat1, 100.0, 200.0);
    generator2.start();

    // First arrival times are the first events on each queue.
    queue1.step();
    queue2.step();
    REQUIRE(queue1.now() != queue2.now());
}
