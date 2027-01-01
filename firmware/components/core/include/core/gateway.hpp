#pragma once

#include "core/time.hpp"

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

namespace chlorophyll {

// The navigation unit only knows plain HTTP. The TCU is the only computer it can reach: every name has our address,
// and each request leaves again over HTTPS, or not at all. Design: docs/radio-gateway.md.

struct GatewayRules {
    std::string carwings_host;  // the OpenCARWINGS of the owner. Empty: no CARWINGS
    std::uint16_t carwings_port = 443;
    std::string carwings_key;  // only ever sent to that server
    bool other_sites = false;
};

struct Forward {
    std::string host;
    std::uint16_t port = 443;
    bool carwings = false;
    std::string head;  // to send, blank line included
    std::uint64_t body_size = 0;
    bool wants_continue = false;  // the unit waits for a "100 Continue" before the body
};

// Size of the head of an HTTP message, blank line included, once it is all there.
std::optional<std::size_t> head_size(std::string_view received);

// What to do with a request. The error is the HTTP status for the unit.
std::expected<Forward, int> forward(std::string_view head, const GatewayRules& rules);

struct Answer {
    std::string head;  // for the unit
    std::optional<std::uint64_t> body_size;  // unknown: until the server closes
};

// The answer of the server, for a unit that cannot follow a link to https.
std::optional<Answer> answer(std::string_view head, bool head_only);

std::string refusal(int status);

// DNS: every name has this address. Empty: no answer.
std::string dns_answer(std::string_view query, std::uint32_t address);

// What the unit may use of the owner's mobile data, per day of UTC.
class DataBudget {
public:
    void add(std::uint64_t bytes, std::optional<WallTime> time);
    bool left(int megabytes_per_day, std::optional<WallTime> time) const;

private:
    std::int64_t day_ = 0;
    std::uint64_t used_ = 0;
};

}  // namespace chlorophyll
