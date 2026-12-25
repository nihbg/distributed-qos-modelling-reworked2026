#include "sim2026/simulation.hpp"

#include <utility>

namespace sim2026 {
namespace {

// Component seed order (documented): devices CL1, ORB1, CL2, CS1, CL3, ORB2,
// CL4 (indices 0-6), then generators RG1, RG2, RGLLCL1-4, RGLLORB1-2,
// RGLLCS1-2 (indices 7-16).
std::unique_ptr<MtRng> make_rng(const ScenarioConfig &config, std::size_t component) {
    return std::make_unique<MtRng>(config.base_seed + 1000 * static_cast<std::uint64_t>(component));
}

std::unique_ptr<CommLine> make_commline(const ScenarioConfig &config, const std::string &name,
                                        EventQueue &queue, Rng &rng) {
    const auto &d = config.devices;
    return std::make_unique<CommLine>(name, queue, rng, d.commline_length_m, d.signal_speed,
                                      d.commline_throughput, d.protocol_delay, d.bit_error_rate,
                                      d.delay_per_error);
}

std::unique_ptr<Orb> make_orb(const ScenarioConfig &config, const std::string &name,
                              EventQueue &queue, Rng &rng) {
    const auto &d = config.devices;
    return std::make_unique<Orb>(name, queue, rng, std::nullopt, d.orb_throughput,
                                 d.marshal_delay_per_bit, d.decision_delay, d.farcall_delay);
}

std::unique_ptr<CsServer> make_cs(const ScenarioConfig &config, const std::string &name,
                                  EventQueue &queue, Rng &rng) {
    const auto &d = config.devices;
    return std::make_unique<CsServer>(name, queue, rng, std::nullopt, d.cs_throughput,
                                      d.marshal_delay_per_bit, d.decision_delay, d.farcall_delay);
}

void add_generator(const ScenarioConfig &config, std::size_t component, EventQueue &queue,
                   RequestFactory &factory, Device &next, RequestType type,
                   const GeneratorParams &params,
                   std::vector<std::unique_ptr<MtRng>> &rngs,
                   std::vector<std::unique_ptr<RequestGenerator>> &generators) {
    rngs.push_back(make_rng(config, component));
    auto generator = std::make_unique<RequestGenerator>(queue, *rngs.back(), factory, next, type,
                                                        params.rate, params.mean_length_bits);
    generator->start();
    generators.push_back(std::move(generator));
}

} // namespace

Simulation::Simulation(const ScenarioConfig &config, double chat1_rate,
                       double chat1_mean_length_bits)
    : config_(config), chat_stats_(config.batches) {
    // Devices, in seed order 0-6.
    rngs_.push_back(make_rng(config_, 0));
    cl1_ = make_commline(config_, "CL1", queue_, *rngs_.back());
    rngs_.push_back(make_rng(config_, 1));
    orb1_ = make_orb(config_, "ORB1", queue_, *rngs_.back());
    rngs_.push_back(make_rng(config_, 2));
    cl2_ = make_commline(config_, "CL2", queue_, *rngs_.back());
    rngs_.push_back(make_rng(config_, 3));
    cs1_ = make_cs(config_, "CS1", queue_, *rngs_.back());
    rngs_.push_back(make_rng(config_, 4));
    cl3_ = make_commline(config_, "CL3", queue_, *rngs_.back());
    rngs_.push_back(make_rng(config_, 5));
    orb2_ = make_orb(config_, "ORB2", queue_, *rngs_.back());
    rngs_.push_back(make_rng(config_, 6));
    cl4_ = make_commline(config_, "CL4", queue_, *rngs_.back());

    cl1_->set_next(orb1_.get());
    orb1_->set_next(cl2_.get());
    cl2_->set_next(cs1_.get());
    cs1_->set_next(cl3_.get());
    cl3_->set_next(orb2_.get());
    orb2_->set_next(cl4_.get());

    // Chat statistics are measured at the last device only (legacy CALCCL4).
    cl4_->set_observer([this](const Request &request) {
        if (request.type == RequestType::Chat1 || request.type == RequestType::Chat2) {
            chat_stats_.add(request.t_processed - request.t_created, queue_.event_count());
        }
    });

    // Generators, in seed order 7-16. RG1 uses the sweep-point overrides.
    const GeneratorParams chat1{chat1_rate, chat1_mean_length_bits};
    add_generator(config_, 7, queue_, factory_, *cl1_, RequestType::Chat1, chat1, rngs_,
                  generators_);
    add_generator(config_, 8, queue_, factory_, *cl1_, RequestType::Chat2, config_.chat2, rngs_,
                  generators_);
    add_generator(config_, 9, queue_, factory_, *cl1_, RequestType::LocalLoad, config_.local_cl,
                  rngs_, generators_);
    add_generator(config_, 10, queue_, factory_, *cl2_, RequestType::LocalLoad, config_.local_cl,
                  rngs_, generators_);
    add_generator(config_, 11, queue_, factory_, *cl3_, RequestType::LocalLoad, config_.local_cl,
                  rngs_, generators_);
    add_generator(config_, 12, queue_, factory_, *cl4_, RequestType::LocalLoad, config_.local_cl,
                  rngs_, generators_);
    add_generator(config_, 13, queue_, factory_, *orb1_, RequestType::LocalLoad, config_.local_orb,
                  rngs_, generators_);
    add_generator(config_, 14, queue_, factory_, *orb2_, RequestType::LocalLoad, config_.local_orb,
                  rngs_, generators_);
    add_generator(config_, 15, queue_, factory_, *cs1_, RequestType::LocalLoad, config_.local_cs1,
                  rngs_, generators_);
    add_generator(config_, 16, queue_, factory_, *cs1_, RequestType::LocalLoad, config_.local_cs2,
                  rngs_, generators_);
}

void Simulation::run() {
    queue_.run_until([this] { return chat_stats_.stop_reason() != StopReason::Running; },
                     config_.max_events_per_point);
    // run_until may stop on the event cap between CL4 samples; flag it here.
    chat_stats_.expire(queue_.event_count());
}

std::size_t Simulation::dropped_total() const {
    std::size_t total = 0;
    for (const Device *device :
         {static_cast<Device *>(cl1_.get()), static_cast<Device *>(orb1_.get()),
          static_cast<Device *>(cl2_.get()), static_cast<Device *>(cs1_.get()),
          static_cast<Device *>(cl3_.get()), static_cast<Device *>(orb2_.get()),
          static_cast<Device *>(cl4_.get())}) {
        total += device->dropped();
    }
    return total;
}

} // namespace sim2026
