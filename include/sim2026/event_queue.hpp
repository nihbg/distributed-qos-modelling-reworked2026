#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <queue>
#include <vector>

#include "sim2026/types.hpp"

namespace sim2026 {

class EventQueue {
public:
    Time now() const { return now_; }

    void schedule(Time when, std::function<void()> action);
    bool step(); // pop earliest, set now(), run action; false if empty
    void run_until(const std::function<bool()> &should_stop, std::size_t max_events);
    std::size_t event_count() const { return event_count_; }
    bool empty() const { return pending_.empty(); }

private:
    struct Event {
        Time time;
        std::uint64_t sequence;
        std::function<void()> action;
    };
    // Top of heap is the smallest (time, sequence).
    struct LaterFirst {
        bool operator()(const Event &a, const Event &b) const {
            if (a.time != b.time) return a.time > b.time;
            return a.sequence > b.sequence;
        }
    };

    std::priority_queue<Event, std::vector<Event>, LaterFirst> pending_;
    Time now_ = 0.0;
    std::uint64_t next_sequence_ = 0;
    std::size_t event_count_ = 0;
};

} // namespace sim2026
