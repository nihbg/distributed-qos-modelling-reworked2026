#pragma once

#include <cstdint>
#include <random>

namespace sim2026 {

class Rng {
public:
    virtual ~Rng() = default;
    virtual double uniform() = 0; // [0, 1)
    virtual double exponential(double mean) = 0;
    virtual std::uint64_t geometric(double success_probability) = 0; // number of trials, >= 1
};

class MtRng final : public Rng {
public:
    explicit MtRng(std::uint64_t seed) : engine_(seed) {}

    double uniform() override;
    double exponential(double mean) override;
    std::uint64_t geometric(double success_probability) override;

private:
    std::mt19937_64 engine_;
};

} // namespace sim2026
