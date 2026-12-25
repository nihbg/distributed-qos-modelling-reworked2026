#include "sim2026/batch_stats.hpp"

#include <cmath>
#include <stdexcept>

namespace sim2026 {

BatchStats::BatchStats(BatchConfig config) : config_(config) {
    if (config_.batch_size < 2) {
        throw std::invalid_argument("batch_size must be >= 2");
    }
    if (config_.min_batches < 1 || config_.max_batches < 1) {
        throw std::invalid_argument("min_batches and max_batches must be >= 1");
    }
    if (!(config_.relative_tolerance > 0.0) || config_.relative_tolerance >= 1.0) {
        throw std::invalid_argument("relative_tolerance must be in (0, 1)");
    }
    reset(0);
}

void BatchStats::reset(std::size_t events_happened) {
    batch_means_ = RunningStats{};
    current_batch_ = RunningStats{};
    skipped_ = 0;
    batches_ = 0;
    samples_ = 0;
    events_at_reset_ = events_happened;
    reason_ = StopReason::Running;
    phase_ = config_.skip > 0 ? Phase::Skipping : Phase::Collecting;
}

void BatchStats::add(double latency, std::size_t events_happened) {
    ++samples_;
    if (reason_ != StopReason::Running) {
        return;
    }
    if (events_happened - events_at_reset_ >= config_.max_events) {
        reason_ = StopReason::MaxEvents;
        return;
    }
    if (phase_ == Phase::Skipping) {
        if (++skipped_ >= config_.skip) {
            phase_ = Phase::Collecting;
            current_batch_ = RunningStats{};
        }
        return;
    }
    current_batch_.add(latency);
    if (current_batch_.count() < config_.batch_size) {
        return;
    }
    batch_means_.add(current_batch_.mean());
    ++batches_;
    current_batch_ = RunningStats{};
    skipped_ = 0;
    phase_ = config_.skip > 0 ? Phase::Skipping : Phase::Collecting;
    if (batches_ >= config_.max_batches) {
        reason_ = StopReason::MaxBatches;
        return;
    }
    const double mean = batch_means_.mean();
    if (batches_ >= config_.min_batches && mean != 0.0 &&
        batch_means_.half_width() / std::abs(mean) <= config_.relative_tolerance) {
        reason_ = StopReason::Converged;
    }
}

void BatchStats::expire(std::size_t events_happened) {
    if (reason_ == StopReason::Running && events_happened - events_at_reset_ >= config_.max_events) {
        reason_ = StopReason::MaxEvents;
    }
}

StatsSnapshot BatchStats::snapshot() const {
    return batch_means_.snapshot();
}

} // namespace sim2026
