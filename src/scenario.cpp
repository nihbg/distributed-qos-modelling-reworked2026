#include "sim2026/scenario.hpp"

#include <iomanip>
#include <sstream>

namespace sim2026 {
namespace {

SweepResult run_point(const ScenarioConfig &config, std::uint64_t seed, double rate,
                      double mean_length_bits, double parameter) {
    ScenarioConfig point_config = config;
    point_config.base_seed = seed;
    Simulation simulation(point_config, rate, mean_length_bits);
    simulation.run();
    const auto &stats = simulation.chat_stats();
    const auto snapshot = stats.snapshot();
    SweepResult result;
    result.parameter = parameter;
    result.mean = snapshot.mean;
    result.half_width = snapshot.half_width;
    result.samples = stats.samples();
    result.batches = stats.batches();
    result.stop = stats.stop_reason();
    return result;
}

const char *stop_name(StopReason reason) {
    switch (reason) {
    case StopReason::Converged:
        return "Converged";
    case StopReason::MaxBatches:
        return "MaxBatches";
    case StopReason::MaxEvents:
        return "MaxEvents";
    case StopReason::Running:
        return "Running";
    }
    return "Running";
}

} // namespace

std::vector<SweepResult> run_length_sweep(const ScenarioConfig &config, std::uint64_t base_seed,
                                          std::size_t max_points) {
    std::vector<SweepResult> results;
    std::size_t index = 0;
    for (double value = 1.0; value <= 24000.0; value += 200.0) {
        if (max_points != 0 && results.size() >= max_points) break;
        results.push_back(run_point(config, base_seed + index, config.chat1.rate, value, value));
        ++index;
    }
    return results;
}

std::vector<SweepResult> run_lambda_sweep(const ScenarioConfig &config, std::uint64_t base_seed,
                                          std::size_t max_points) {
    std::vector<SweepResult> results;
    std::size_t index = 0;
    for (double value = 1.0; value <= 1000.0; value += 50.0) {
        if (max_points != 0 && results.size() >= max_points) break;
        results.push_back(
            run_point(config, base_seed + index, value, config.chat1.mean_length_bits, value));
        ++index;
    }
    return results;
}

std::string to_csv(const std::vector<SweepResult> &results) {
    std::ostringstream out;
    out << "parameter,mean,half_width,samples,batches,stop_reason\n";
    out << std::setprecision(10);
    for (const auto &result : results) {
        out << result.parameter << ',' << result.mean << ',' << result.half_width << ','
            << result.samples << ',' << result.batches << ',' << stop_name(result.stop) << '\n';
    }
    return out.str();
}

} // namespace sim2026
