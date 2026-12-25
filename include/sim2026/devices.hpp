#pragma once

#include <cstddef>
#include <optional>
#include <string>

#include "sim2026/device.hpp"

namespace sim2026 {

class CommLine final : public Device {
public:
    CommLine(std::string name, EventQueue &queue, Rng &rng, double length_m, double signal_speed,
             double throughput, double protocol_delay, double bit_error_rate, double delay_per_error,
             std::size_t max_queue = 10000);
    double service_time(const Request &request, Rng &rng) const override;

private:
    double length_m_;
    double signal_speed_;
    double throughput_;
    double protocol_delay_;
    double bit_error_rate_;
    double delay_per_error_;
};

class Orb final : public Device {
public:
    Orb(std::string name, EventQueue &queue, Rng &rng, std::optional<double> delay_per_request,
        double throughput, double marshal_delay_per_bit, double decision_delay, double farcall_delay,
        double farcall_probability = 0.0, std::size_t max_queue = 10000);
    double service_time(const Request &request, Rng &rng) const override;

private:
    std::optional<double> delay_per_request_;
    double throughput_;
    double marshal_delay_per_bit_;
    double decision_delay_;
    double farcall_delay_;
    double farcall_probability_;
};

class CsServer final : public Device {
public:
    CsServer(std::string name, EventQueue &queue, Rng &rng, std::optional<double> delay_per_request,
             double throughput, double marshal_delay_per_bit, double decision_delay,
             double farcall_delay, double farcall_probability = 0.0, std::size_t max_queue = 10000);
    double service_time(const Request &request, Rng &rng) const override;

private:
    std::optional<double> delay_per_request_;
    double throughput_;
    double marshal_delay_per_bit_;
    double decision_delay_;
    double farcall_delay_;
    double farcall_probability_;
};

} // namespace sim2026
