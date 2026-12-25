#include "sim2026/device.hpp"

#include <stdexcept>
#include <utility>

namespace sim2026 {

Device::Device(std::string name, EventQueue &queue, Rng &rng, std::size_t max_queue)
    : queue_(queue), rng_(rng), name_(std::move(name)), max_queue_(max_queue) {
    if (max_queue_ < 1) {
        throw std::invalid_argument("max_queue must be >= 1");
    }
}

void Device::accept(std::unique_ptr<Request> request) {
    request->t_accepted = queue_.now();
    if (waiting_.size() >= max_queue_) {
        ++dropped_;
        return;
    }
    waiting_.push_back(std::move(request));
    if (!busy()) {
        start_service();
    }
}

void Device::start_service() {
    if (waiting_.empty() || busy()) {
        return;
    }
    busy_ = std::move(waiting_.front());
    waiting_.pop_front();
    busy_->t_service_start = queue_.now();
    const double duration = service_time(*busy_, rng_);
    if (!(duration >= 0.0)) {
        throw std::invalid_argument("service time must be >= 0");
    }
    queue_.schedule(queue_.now() + duration, [this] { on_completion(); });
}

void Device::on_completion() {
    std::unique_ptr<Request> finished = std::move(busy_);
    finished->t_processed = queue_.now();
    busy_time_ += finished->t_processed - finished->t_service_start;
    ++completed_;
    if (observer_) {
        observer_(*finished);
    }
    // LocalLoad requests are background load: they are consumed by the
    // device they were injected into and never forwarded (legacy
    // COMMLINE/ORB/CS onprocessed all delete LOCALLOAD here).
    if (finished->type != RequestType::LocalLoad && next_ != nullptr) {
        next_->accept(std::move(finished));
    }
    // finished is discarded for LocalLoad requests and when next_ is null.
    if (!waiting_.empty()) {
        start_service();
    }
}

} // namespace sim2026
