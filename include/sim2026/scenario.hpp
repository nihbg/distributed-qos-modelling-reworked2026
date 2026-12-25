#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "sim2026/batch_stats.hpp"
#include "sim2026/simulation.hpp"

namespace sim2026 {

struct SweepResult {
    double parameter = 0.0;
    double mean = 0.0;
    double half_width = 0.0;
    std::size_t samples = 0;
    std::size_t batches = 0;
    StopReason stop = StopReason::Running;
};

// max_points == 0 runs the whole sweep. Each point gets a fresh
// Simulation seeded base_seed + point_index.
std::vector<SweepResult> run_length_sweep(const ScenarioConfig &config, std::uint64_t base_seed,
                                          std::size_t max_points = 0);
std::vector<SweepResult> run_lambda_sweep(const ScenarioConfig &config, std::uint64_t base_seed,
                                          std::size_t max_points = 0);

std::string to_csv(const std::vector<SweepResult> &results);

} // namespace sim2026
