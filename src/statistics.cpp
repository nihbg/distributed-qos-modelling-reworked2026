#include "sim2026/statistics.hpp"

#include <cmath>
#include <limits>
#include <stdexcept>

namespace sim2026 {
namespace {

// Regularised incomplete beta I_x(a, b) via Lentz's continued fraction.
double betacf(double a, double b, double x) {
    constexpr int max_iterations = 200;
    constexpr double epsilon = 3.0e-14;
    constexpr double fp_min = 1.0e-300;
    const double qab = a + b;
    const double qap = a + 1.0;
    const double qam = a - 1.0;
    double c = 1.0;
    double d = 1.0 - qab * x / qap;
    if (std::abs(d) < fp_min) d = fp_min;
    d = 1.0 / d;
    double h = d;
    for (int m = 1; m <= max_iterations; ++m) {
        const int m2 = 2 * m;
        double aa = static_cast<double>(m) * (b - static_cast<double>(m)) * x /
                    ((qam + static_cast<double>(m2)) * (a + static_cast<double>(m2)));
        d = 1.0 + aa * d;
        if (std::abs(d) < fp_min) d = fp_min;
        c = 1.0 + aa / c;
        if (std::abs(c) < fp_min) c = fp_min;
        d = 1.0 / d;
        h *= d * c;
        aa = -(a + static_cast<double>(m)) * (qab + static_cast<double>(m)) * x /
             ((a + static_cast<double>(m2)) * (qap + static_cast<double>(m2)));
        d = 1.0 + aa * d;
        if (std::abs(d) < fp_min) d = fp_min;
        c = 1.0 + aa / c;
        if (std::abs(c) < fp_min) c = fp_min;
        d = 1.0 / d;
        const double delta = d * c;
        h *= delta;
        if (std::abs(delta - 1.0) < epsilon) break;
    }
    return h;
}

double regularised_incomplete_beta(double a, double b, double x) {
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    const double log_front = std::lgamma(a + b) - std::lgamma(a) - std::lgamma(b) +
                             a * std::log(x) + b * std::log(1.0 - x);
    const double front = std::exp(log_front);
    if (x < (a + 1.0) / (a + b + 2.0)) {
        return front * betacf(a, b, x) / a;
    }
    return 1.0 - front * betacf(b, a, 1.0 - x) / b;
}

// CDF of Student's t with df degrees of freedom.
double student_t_cdf(double t, std::int64_t df) {
    const double x = static_cast<double>(df) / (static_cast<double>(df) + t * t);
    const double ib = regularised_incomplete_beta(0.5 * static_cast<double>(df), 0.5, x);
    return t >= 0.0 ? 1.0 - 0.5 * ib : 0.5 * ib;
}

} // namespace

double student_t_quantile(double confidence, std::int64_t df) {
    if (!(confidence > 0.0) || confidence >= 1.0) {
        throw std::invalid_argument("confidence must be in (0, 1)");
    }
    if (df < 1) {
        throw std::invalid_argument("degrees of freedom must be >= 1");
    }
    const double target = 0.5 * (1.0 + confidence);
    double lo = 0.0;
    double hi = 1000.0;
    while (student_t_cdf(hi, df) < target) {
        hi *= 2.0;
    }
    for (int iteration = 0; iteration < 200; ++iteration) {
        const double mid = 0.5 * (lo + hi);
        if (student_t_cdf(mid, df) < target) {
            lo = mid;
        } else {
            hi = mid;
        }
        if (hi - lo < 1.0e-12) break;
    }
    return 0.5 * (lo + hi);
}

void RunningStats::add(double value) {
    ++n_;
    const double delta = value - mean_;
    mean_ += delta / static_cast<double>(n_);
    m2_ += delta * (value - mean_);
}

double RunningStats::sample_variance() const {
    if (n_ < 2) return 0.0;
    return m2_ / static_cast<double>(n_ - 1);
}

double RunningStats::sample_stddev() const {
    return std::sqrt(sample_variance());
}

double RunningStats::half_width(double confidence) const {
    if (n_ < 2) return std::numeric_limits<double>::quiet_NaN();
    return student_t_quantile(confidence, static_cast<std::int64_t>(n_ - 1)) *
           std::sqrt(sample_variance() / static_cast<double>(n_));
}

StatsSnapshot RunningStats::snapshot(double confidence) const {
    StatsSnapshot snap;
    snap.n = n_;
    snap.mean = mean();
    snap.sample_stddev = sample_stddev();
    snap.half_width = n_ >= 2 ? half_width(confidence) : 0.0;
    return snap;
}

} // namespace sim2026
