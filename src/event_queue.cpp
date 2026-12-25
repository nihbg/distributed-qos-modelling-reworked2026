#include "sim2026/event_queue.hpp"

#include <cmath>
#include <stdexcept>

namespace sim2026 {

void EventQueue::schedule(Time when, std::function<void()> action) {
    if (!std::isfinite(when) || when < now_) {
        throw std::invalid_argument("event time must be finite and not in the past");
    }
    pending_.push(Event{when, next_sequence_++, std::move(action)});
}

bool EventQueue::step() {
    if (pending_.empty()) {
        return false;
    }
    Event event = pending_.top(); // copy: priority_queue::top() is const
    pending_.pop();
    now_ = event.time;
    ++event_count_;
    event.action();
    return true;
}

void EventQueue::run_until(const std::function<bool()> &should_stop, std::size_t max_events) {
    std::size_t fired = 0;
    while (!should_stop() && fired < max_events && step()) {
        ++fired;
    }
}

} // namespace sim2026
