#pragma once

#include "core/command.hpp"

#include <optional>

namespace chlorophyll {

// Safety rules of docs/mqtt.md. They hold even if the server is wrong or compromised.

inline constexpr int kMinBatteryMv = 12000;  // proposal, to be measured on the car

// A command may not be planned, nor stay valid, for longer. Otherwise it could wait in the queue forever.
inline constexpr std::chrono::seconds kHorizon = 48h;

// Allows a burst, then a steady rate. Plain data: it can be kept in RTC memory during deep sleep,
// or a restart would give a fresh allowance.
class RateLimiter {
public:
    static constexpr int kBurst = 6;
    static constexpr std::chrono::seconds kRefill = 30min;

    bool try_take(WallTime now);

private:
    int available_ = kBurst;
    WallTime last_refill_{};
};

struct Conditions {
    std::optional<WallTime> now;    // empty until the network gave the time
    std::optional<int> battery_mv;  // empty if it cannot be read, which refuses commands
    bool car_on;                    // IGN
};

enum class Ruling { kRun, kExpired, kRefused };

struct Verdict {
    Ruling ruling;
    std::optional<Reason> reason = {};  // set when refused
};

// Last check, just before a command runs. Takes from the allowance only if the command may run.
Verdict judge(const Command& command, const Conditions& conditions, RateLimiter& limiter);

}  // namespace chlorophyll
