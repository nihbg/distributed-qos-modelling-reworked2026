#include <catch2/catch_test_macros.hpp>

#include "sim2026/types.hpp"

using namespace sim2026;

TEST_CASE("RequestFactory assigns increasing ids and stamps t_created") {
    RequestFactory factory;
    auto first = factory.make(RequestType::Chat1, 200.0, 1.5);
    auto second = factory.make(RequestType::Chat2, 400.0, 2.5);

    REQUIRE(first->id == 1);
    REQUIRE(second->id == 2);
    REQUIRE(first->t_created == 1.5);
    REQUIRE(second->t_created == 2.5);
    REQUIRE(first->type == RequestType::Chat1);
    REQUIRE(first->length_bits == 200.0);
    REQUIRE(first->t_accepted == 0.0);
    REQUIRE(factory.next_id() == 3);
}
