#pragma once

#include <cstddef>

#include "sim2026/statistics.hpp"

namespace sim2026 {

struct BatchConfig {
    std::size_t batch_size = 100;
    std::size_t skip = 100;
    std::size_t min_batches = 5;
    std::size_t max_batches = 10000;
    double relative_tolerance = 0.05;
    std::size_t max_events = 500000;
};

enum class StopReason { Running, Converged, MaxBatches, MaxEvents };

class BatchStats {
public:
    explicit BatchStats(BatchConfig config);
    void reset(std::size_t events_happened = 0);
    void add(double latency, std::size_t events_happened);
    void expire(std::size_t events_happened); // flag MaxEvents when the event cap is reached
    StopReason stop_reason() const { return reason_; }
    StatsSnapshot snapshot() const;
    std::size_t batches() const { return batches_; }
    std::size_t samples() const { return samples_; }

private:
    enum class Phase { Skipping, Collecting };

    BatchConfig config_;
    RunningStats batch_means_;
    RunningStats current_batch_;
    std::size_t skipped_ = 0;
    std::size_t batches_ = 0;
    std::size_t samples_ = 0;
    std::size_t events_at_reset_ = 0;
    StopReason reason_ = StopReason::Running;
    Phase phase_ = Phase::Skipping;
};

} // namespace sim2026
