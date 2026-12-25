#include "sim2026/devices.hpp"

#include <cmath>
#include <stdexcept>

namespace sim2026 {
namespace {

void require_positive(const char *what, double value) {
    if (!(value > 0.0) || !std::isfinite(value)) {
        throw std::invalid_argument(std::string(what) + " must be positive and finite");
    }
}

void require_non_negative(const char *what, double value) {
    if (!(value >= 0.0) || !std::isfinite(value)) {
        throw std::invalid_argument(std::string(what) + " must be >= 0 and finite");
    }
}

void require_probability(const char *what, double value, bool allow_one) {
    if (!(value >= 0.0) || (allow_one ? value > 1.0 : value >= 1.0)) {
        throw std::invalid_argument(std::string(what) + " is out of range");
    }
}

double orb_like_service_time(const Request &request, Rng &rng, std::optional<double> delay_per_request,
                             double throughput, double marshal_delay_per_bit, double decision_delay,
                             double farcall_delay, double farcall_probability) {
    const double fixed = delay_per_request.value_or(decision_delay);
    double cost = fixed + request.length_bits / throughput +
                  request.length_bits * marshal_delay_per_bit;
    if (rng.uniform() < farcall_probability) {
        cost += farcall_delay;
    }
    return cost;
}

} // namespace

CommLine::CommLine(std::string name, EventQueue &queue, Rng &rng, double length_m, double signal_speed,
                   double throughput, double protocol_delay, double bit_error_rate, double delay_per_error,
                   std::size_t max_queue)
    : Device(std::move(name), queue, rng, max_queue), length_m_(length_m),
      signal_speed_(signal_speed), throughput_(throughput), protocol_delay_(protocol_delay),
      bit_error_rate_(bit_error_rate), delay_per_error_(delay_per_error) {
    require_non_negative("length_m", length_m_);
    require_positive("signal_speed", signal_speed_);
    require_positive("throughput", throughput_);
    require_non_negative("protocol_delay", protocol_delay_);
    require_probability("bit_error_rate", bit_error_rate_, /*allow_one=*/false);
    require_non_negative("delay_per_error", delay_per_error_);
}

double CommLine::service_time(const Request &request, Rng &rng) const {
    const double success = std::pow(1.0 - bit_error_rate_, request.length_bits);
    const double attempts = static_cast<double>(rng.geometric(success));
    const double per_attempt =
        length_m_ / signal_speed_ + request.length_bits / throughput_ + protocol_delay_;
    return attempts * per_attempt + (attempts - 1.0) * delay_per_error_;
}

Orb::Orb(std::string name, EventQueue &queue, Rng &rng, std::optional<double> delay_per_request,
         double throughput, double marshal_delay_per_bit, double decision_delay, double farcall_delay,
         double farcall_probability, std::size_t max_queue)
    : Device(std::move(name), queue, rng, max_queue), delay_per_request_(delay_per_request),
      throughput_(throughput), marshal_delay_per_bit_(marshal_delay_per_bit),
      decision_delay_(decision_delay), farcall_delay_(farcall_delay),
      farcall_probability_(farcall_probability) {
    require_positive("throughput", throughput_);
    require_non_negative("marshal_delay_per_bit", marshal_delay_per_bit_);
    require_non_negative("decision_delay", decision_delay_);
    require_non_negative("farcall_delay", farcall_delay_);
    require_probability("farcall_probability", farcall_probability_, /*allow_one=*/true);
    if (delay_per_request_ && !(delay_per_request_.value() >= 0.0)) {
        throw std::invalid_argument("delay_per_request must be >= 0");
    }
}

double Orb::service_time(const Request &request, Rng &rng) const {
    return orb_like_service_time(request, rng, delay_per_request_, throughput_, marshal_delay_per_bit_,
                                 decision_delay_, farcall_delay_, farcall_probability_);
}

CsServer::CsServer(std::string name, EventQueue &queue, Rng &rng,
                   std::optional<double> delay_per_request, double throughput,
                   double marshal_delay_per_bit, double decision_delay, double farcall_delay,
                   double farcall_probability, std::size_t max_queue)
    : Device(std::move(name), queue, rng, max_queue), delay_per_request_(delay_per_request),
      throughput_(throughput), marshal_delay_per_bit_(marshal_delay_per_bit),
      decision_delay_(decision_delay), farcall_delay_(farcall_delay),
      farcall_probability_(farcall_probability) {
    require_positive("throughput", throughput_);
    require_non_negative("marshal_delay_per_bit", marshal_delay_per_bit_);
    require_non_negative("decision_delay", decision_delay_);
    require_non_negative("farcall_delay", farcall_delay_);
    require_probability("farcall_probability", farcall_probability_, /*allow_one=*/true);
    if (delay_per_request_ && !(delay_per_request_.value() >= 0.0)) {
        throw std::invalid_argument("delay_per_request must be >= 0");
    }
}

double CsServer::service_time(const Request &request, Rng &rng) const {
    return orb_like_service_time(request, rng, delay_per_request_, throughput_, marshal_delay_per_bit_,
                                 decision_delay_, farcall_delay_, farcall_probability_);
}

} // namespace sim2026
