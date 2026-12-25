#include "sim2026/types.hpp"

namespace sim2026 {

std::unique_ptr<Request> RequestFactory::make(RequestType type, double length_bits, Time now) {
    auto request = std::make_unique<Request>();
    request->id = next_id_++;
    request->type = type;
    request->length_bits = length_bits;
    request->t_created = now;
    return request;
}

} // namespace sim2026
