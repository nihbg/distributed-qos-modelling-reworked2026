#include "sim2026/rng.hpp"

#include <stdexcept>

namespace sim2026 {

double MtRng::uniform() {
    return std::uniform_real_distribution<double>(0.0, 1.0)(engine_);
}

double MtRng::exponential(double mean) {
    if (!(mean > 0.0) || !std::isfinite(mean)) {
        throw std::invalid_argument("exponential mean must be positive and finite");
    }
    return std::exponential_distribution<double>(1.0 / mean)(engine_);
}

std::uint64_t MtRng::geometric(double success_probability) {
    if (!(success_probability > 0.0) || success_probability > 1.0) {
        throw std::invalid_argument("geometric success probability must be in (0, 1]");
    }
    if (success_probability == 1.0) {
        return 1; // std::geometric_distribution requires p < 1
    }
    // std::geometric_distribution counts failures before the first success.
    return std::geometric_distribution<std::uint64_t>(success_probability)(engine_) + 1;
}

} // namespace sim2026
