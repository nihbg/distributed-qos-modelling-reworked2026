#pragma once

#include <cstdint>
#include <memory>

namespace sim2026 {

using Time = double; // seconds

enum class RequestType { Chat1, Chat2, LocalLoad };

struct Request {
    std::uint64_t id = 0;
    RequestType type = RequestType::Chat1;
    double length_bits = 0.0;
    Time t_created = 0.0;
    Time t_accepted = 0.0;
    Time t_service_start = 0.0;
    Time t_processed = 0.0;
};

class RequestFactory {
public:
    std::unique_ptr<Request> make(RequestType type, double length_bits, Time now);
    std::uint64_t next_id() const { return next_id_; }

private:
    std::uint64_t next_id_ = 1;
};

} // namespace sim2026
