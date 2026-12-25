#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "sim2026/scenario.hpp"
#include "sim2026/simulation.hpp"

namespace {

void print_usage(const char *program) {
    std::cerr << "Usage: " << program
              << " [--mode length|lambda] [--seed N] [--out PATH] [--max-events N]\n";
}

// Strict unsigned parse: digits only (no sign, no trailing junk, no overflow).
bool parse_u64(const char *text, std::uint64_t &value) {
    if (text == nullptr || *text == '\0') {
        return false;
    }
    for (const char *p = text; *p != '\0'; ++p) {
        if (*p < '0' || *p > '9') {
            return false;
        }
    }
    try {
        value = std::stoull(text);
    } catch (...) {
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char **argv) {
    std::string mode = "length";
    std::uint64_t seed = 42;
    std::string out_path;
    std::size_t max_events = 10'000'000;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto next_value = [&]() -> const char * {
            if (i + 1 >= argc) {
                print_usage(argv[0]);
                std::exit(2);
            }
            return argv[++i];
        };
        if (arg == "--mode") {
            mode = next_value();
            if (mode != "length" && mode != "lambda") {
                print_usage(argv[0]);
                return 2;
            }
        } else if (arg == "--seed") {
            if (!parse_u64(next_value(), seed)) {
                print_usage(argv[0]);
                return 2;
            }
        } else if (arg == "--out") {
            out_path = next_value();
        } else if (arg == "--max-events") {
            std::uint64_t parsed = 0;
            if (!parse_u64(next_value(), parsed)) {
                print_usage(argv[0]);
                return 2;
            }
            max_events = static_cast<std::size_t>(parsed);
        } else {
            print_usage(argv[0]);
            return 2;
        }
    }

    sim2026::ScenarioConfig config;
    config.base_seed = seed;
    config.max_events_per_point = max_events;
    config.batches.max_events = max_events;

    const auto results = (mode == "length")
                             ? sim2026::run_length_sweep(config, seed)
                             : sim2026::run_lambda_sweep(config, seed);
    const std::string csv = sim2026::to_csv(results);

    if (out_path.empty()) {
        std::cout << csv;
    } else {
        std::ofstream out(out_path);
        if (!out) {
            std::cerr << "Cannot open " << out_path << '\n';
            return 1;
        }
        out << csv;
    }
    return 0;
}
