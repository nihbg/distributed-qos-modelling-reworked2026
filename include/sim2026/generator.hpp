#pragma once

#include <string>

#include "sim2026/device.hpp"
#include "sim2026/event_queue.hpp"
#include "sim2026/rng.hpp"
#include "sim2026/types.hpp"

namespace sim2026 {

class RequestGenerator {
public:
    RequestGenerator(EventQueue &queue, Rng &rng, RequestFactory &factory, Device &next,
                     RequestType type, double rate_per_second, double mean_length_bits);
    void start();
    void set_rate(double rate_per_second);
    void set_mean_length(double mean_length_bits);
    double rate() const { return rate_; }
    double mean_length() const { return mean_length_; }

private:
    void schedule_next();
    void on_arrival();

    EventQueue &queue_;
    Rng &rng_;
    RequestFactory &factory_;
    Device &next_;
    RequestType type_;
    double rate_;
    double mean_length_;
};

} // namespace sim2026
