#pragma once

#include <cstddef>
#include <cstdint>

namespace sim2026 {

// Two-sided central probability `confidence` (e.g. 0.95), degrees of freedom >= 1.
double student_t_quantile(double confidence, std::int64_t df);

struct StatsSnapshot {
    std::size_t n = 0;
    double mean = 0.0;
    double sample_stddev = 0.0;
    double half_width = 0.0;
};

class RunningStats {
public:
    void add(double value);
    std::size_t count() const { return n_; }
    double mean() const { return n_ == 0 ? 0.0 : mean_; }
    double sample_variance() const; // 0.0 when n < 2
    double sample_stddev() const;
    double half_width(double confidence = 0.95) const; // quiet_NaN when n < 2
    StatsSnapshot snapshot(double confidence = 0.95) const;

private:
    std::size_t n_ = 0;
    double mean_ = 0.0;
    double m2_ = 0.0;
};

} // namespace sim2026
