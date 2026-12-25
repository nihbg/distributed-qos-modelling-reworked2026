#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <vector>

#include "sim2026/event_queue.hpp"

using namespace sim2026;

TEST_CASE("EventQueue fires in time order, FIFO for equal times") {
    EventQueue queue;
    std::vector<int> fired;
    queue.schedule(2.0, [&] { fired.push_back(3); });
    queue.schedule(1.0, [&] { fired.push_back(1); });
    queue.schedule(1.0, [&] { fired.push_back(2); });

    REQUIRE(queue.step());
    REQUIRE(queue.now() == Catch::Approx(1.0));
    REQUIRE(queue.step());
    REQUIRE(queue.step());
    REQUIRE_FALSE(queue.step());
    REQUIRE(fired == std::vector<int>({1, 2, 3}));
    REQUIRE(queue.event_count() == 3);
}

TEST_CASE("EventQueue rejects events in the past") {
    EventQueue queue;
    queue.schedule(1.0, [] {});
    REQUIRE(queue.step());
    REQUIRE_THROWS_AS(queue.schedule(0.5, [] {}), std::invalid_argument);
    REQUIRE_THROWS_AS(queue.schedule(std::numeric_limits<double>::infinity(), [] {}),
                      std::invalid_argument);
}

TEST_CASE("Events scheduled during dispatch run before later events") {
    EventQueue queue;
    std::vector<int> fired;
    queue.schedule(1.0, [&] {
        fired.push_back(1);
        queue.schedule(queue.now() + 0.5, [&] { fired.push_back(2); });
    });
    queue.schedule(2.0, [&] { fired.push_back(3); });

    queue.run_until([] { return false; }, 10);
    REQUIRE(fired == std::vector<int>({1, 2, 3}));
}

TEST_CASE("run_until stops on predicate and on max_events") {
    EventQueue queue;
    int fired = 0;
    for (int i = 0; i < 10; ++i) {
        queue.schedule(static_cast<double>(i), [&] { ++fired; });
    }
    queue.run_until([&] { return fired >= 3; }, 100);
    REQUIRE(fired == 3);

    EventQueue queue2;
    int fired2 = 0;
    for (int i = 0; i < 10; ++i) {
        queue2.schedule(static_cast<double>(i), [&] { ++fired2; });
    }
    queue2.run_until([] { return false; }, 4);
    REQUIRE(fired2 == 4);
    REQUIRE(queue2.event_count() == 4);
    REQUIRE_FALSE(queue2.empty());
}
