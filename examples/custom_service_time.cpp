// Example: use the sim2026 library as a bare event engine.
//
// Single-server queue, Poisson arrivals, two service-time distributions
// with the same mean (0.01 s): exponential (M/M/1) and Erlang-4
// (M/E4/1). The Erlang server is a Device whose service_time() is the
// sum of k exponentials — no library changes are needed to change the
// service-time distribution; only the Device subclass changes.
//
// Build (from the rewrite2026 directory):
//   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
//   cmake --build build -j
//   ./build/custom_service_time

#include <iostream>
#include <string>

#include "sim2026/batch_stats.hpp"
#include "sim2026/device.hpp"
#include "sim2026/event_queue.hpp"
#include "sim2026/generator.hpp"
#include "sim2026/rng.hpp"
#include "sim2026/types.hpp"

using namespace sim2026;

namespace {

class ExponentialServer final : public Device {
public:
    ExponentialServer(std::string name, EventQueue &queue, Rng &rng, double mean_service_seconds)
        : Device(std::move(name), queue, rng), mean_service_(mean_service_seconds) {}

    double service_time(const Request &, Rng &rng) const override {
        return rng.exponential(mean_service_);
    }

private:
    double mean_service_;
};

class ErlangServer final : public Device {
public:
    ErlangServer(std::string name, EventQueue &queue, Rng &rng, double mean_service_seconds,
                 unsigned int stages)
        : Device(std::move(name), queue, rng), mean_service_(mean_service_seconds),
          stages_(stages) {
        if (stages_ < 1) {
            throw std::invalid_argument("Erlang stages must be >= 1");
        }
    }

    double service_time(const Request &, Rng &rng) const override {
        // Erlang-k: sum of k exponentials, each with mean mean_service / k.
        double total = 0.0;
        for (unsigned int i = 0; i < stages_; ++i) {
            total += rng.exponential(mean_service_ / static_cast<double>(stages_));
        }
        return total;
    }

private:
    double mean_service_;
    unsigned int stages_;
};

} // namespace

int main() {
    // Arrival rate 80/s, mean service 0.01 s => utilisation rho = 0.8.
    // Theory: M/M/1 mean response = 1/(100-80) = 0.050 s;
    // M/E4/1 mean response ~= 0.035 s (lower variance, less queueing).
    constexpr double arrival_rate = 80.0;
    constexpr double mean_service = 0.01;

    // Each scenario is built on its own EventQueue so lifetimes are
    // simple: queue, RNGs, factory, server, generator, statistics.
    auto run_scenario = [&](const char *distribution, auto make_server) {
        EventQueue queue;
        MtRng server_rng(42);
        MtRng generator_rng(1042);
        RequestFactory factory;
        auto server = make_server("server", queue, server_rng);
        BatchStats stats(BatchConfig{});
        server->set_observer([&](const Request &request) {
            stats.add(request.t_processed - request.t_created, queue.event_count());
        });
        RequestGenerator generator(queue, generator_rng, factory, *server, RequestType::Chat1,
                                    arrival_rate, 1.0);
        generator.start();
        queue.run_until([&] { return stats.stop_reason() != StopReason::Running; }, 2'000'000);
        stats.expire(queue.event_count());
        const auto snapshot = stats.snapshot();
        std::cout << distribution << ": stop=" << static_cast<int>(stats.stop_reason())
                  << " mean_response=" << snapshot.mean << " half_width=" << snapshot.half_width
                  << " batches=" << stats.batches() << " samples=" << stats.samples()
                  << " completed=" << server->completed() << " dropped=" << server->dropped()
                  << " utilisation=" << server->busy_time() / queue.now() << '\n';
    };

    run_scenario("M/M/1 (exponential service)", [&](std::string name, EventQueue &queue, Rng &rng) {
        return std::make_unique<ExponentialServer>(std::move(name), queue, rng, mean_service);
    });
    run_scenario("M/E4/1 (Erlang-4 service)", [&](std::string name, EventQueue &queue, Rng &rng) {
        return std::make_unique<ErlangServer>(std::move(name), queue, rng, mean_service, 4);
    });
    return 0;
}
