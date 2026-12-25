#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "sim2026/batch_stats.hpp"
#include "sim2026/device.hpp"
#include "sim2026/devices.hpp"
#include "sim2026/event_queue.hpp"
#include "sim2026/generator.hpp"
#include "sim2026/rng.hpp"
#include "sim2026/types.hpp"

namespace sim2026 {

struct DeviceParams {
    double commline_length_m = 20000.0;
    double signal_speed = 1e8;
    double commline_throughput = 100e6;
    double protocol_delay = 440e-6;
    double bit_error_rate = 1e-8;
    double delay_per_error = 0.0;
    double orb_throughput = 20e6;
    double cs_throughput = 1e6;
    double marshal_delay_per_bit = 2e-6;
    double decision_delay = 1e-4;
    double farcall_delay = 1e-3;
};

struct GeneratorParams {
    double rate = 0.0;
    double mean_length_bits = 0.0;
};

struct ScenarioConfig {
    DeviceParams devices;
    GeneratorParams chat1{125.0, 200.0};
    GeneratorParams chat2{15.0, 400.0};
    GeneratorParams local_cl{400.0, 16000.0};
    GeneratorParams local_orb{100.0, 800.0};
    GeneratorParams local_cs1{80.0, 400.0};
    GeneratorParams local_cs2{160.0, 24.0};
    BatchConfig batches{};
    std::uint64_t base_seed = 42;
    std::size_t max_events_per_point = 10'000'000;
};

class Simulation {
public:
    // chat1_rate / chat1_mean_length_bits override config.chat1 for the sweep point.
    Simulation(const ScenarioConfig &config, double chat1_rate, double chat1_mean_length_bits);
    void run();
    const BatchStats &chat_stats() const { return chat_stats_; }
    const EventQueue &event_queue() const { return queue_; }
    std::size_t dropped_total() const;

private:
    ScenarioConfig config_;
    EventQueue queue_;
    RequestFactory factory_;
    BatchStats chat_stats_;
    std::vector<std::unique_ptr<MtRng>> rngs_;
    std::unique_ptr<CommLine> cl1_;
    std::unique_ptr<Orb> orb1_;
    std::unique_ptr<CommLine> cl2_;
    std::unique_ptr<CsServer> cs1_;
    std::unique_ptr<CommLine> cl3_;
    std::unique_ptr<Orb> orb2_;
    std::unique_ptr<CommLine> cl4_;
    std::vector<std::unique_ptr<RequestGenerator>> generators_;
};

} // namespace sim2026
