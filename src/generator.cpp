#include "sim2026/generator.hpp"

#include <stdexcept>

namespace sim2026 {
namespace {
void require_positive(const char *what, double value) {
    if (!(value > 0.0) || !std::isfinite(value)) {
        throw std::invalid_argument(std::string(what) + " must be positive and finite");
    }
}
} // namespace

RequestGenerator::RequestGenerator(EventQueue &queue, Rng &rng, RequestFactory &factory, Device &next,
                                   RequestType type, double rate_per_second, double mean_length_bits)
    : queue_(queue), rng_(rng), factory_(factory), next_(next), type_(type), rate_(rate_per_second),
      mean_length_(mean_length_bits) {
    require_positive("rate_per_second", rate_);
    require_positive("mean_length_bits", mean_length_);
}

void RequestGenerator::start() {
    schedule_next();
}

void RequestGenerator::set_rate(double rate_per_second) {
    require_positive("rate_per_second", rate_per_second);
    rate_ = rate_per_second;
}

void RequestGenerator::set_mean_length(double mean_length_bits) {
    require_positive("mean_length_bits", mean_length_bits);
    mean_length_ = mean_length_bits;
}

void RequestGenerator::schedule_next() {
    queue_.schedule(queue_.now() + rng_.exponential(1.0 / rate_),
                    [this] { on_arrival(); });
}

void RequestGenerator::on_arrival() {
    auto request = factory_.make(type_, rng_.exponential(mean_length_), queue_.now());
    next_.accept(std::move(request));
    schedule_next();
}

} // namespace sim2026
