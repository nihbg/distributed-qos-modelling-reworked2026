#pragma once

#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <string>

#include "sim2026/event_queue.hpp"
#include "sim2026/rng.hpp"
#include "sim2026/types.hpp"

namespace sim2026 {

class Device {
public:
    Device(std::string name, EventQueue &queue, Rng &rng, std::size_t max_queue = 10000);
    virtual ~Device() = default;

    void set_next(Device *next) { next_ = next; }
    void set_observer(std::function<void(const Request &)> observer) {
        observer_ = std::move(observer);
    }
    void accept(std::unique_ptr<Request> request);
    std::size_t dropped() const { return dropped_; }
    std::size_t completed() const { return completed_; }
    Time busy_time() const { return busy_time_; }
    bool busy() const { return busy_ != nullptr; }

protected:
    virtual double service_time(const Request &request, Rng &rng) const = 0;

    EventQueue &queue_;
    Rng &rng_;
    std::string name_;
    std::size_t max_queue_;
    std::deque<std::unique_ptr<Request>> waiting_;
    std::unique_ptr<Request> busy_;
    Device *next_ = nullptr;
    std::function<void(const Request &)> observer_;
    std::size_t dropped_ = 0;
    std::size_t completed_ = 0;
    Time busy_time_ = 0.0;

private:
    void start_service();
    void on_completion();
};

} // namespace sim2026
