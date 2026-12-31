#pragma once

#include "core/command.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace chlorophyll {

// Safety rules of docs/mqtt.md. They hold even if the server is wrong or compromised.

// The 12 V battery at rest, from good to empty: about 50, 30 and 20 % of charge for lead-acid. No published
// value says when a Leaf no longer starts: to be checked on the car.
enum class Battery : std::uint8_t {
    kGood,
    kLow,      // the modem is cut between check-ins
    kVeryLow,  // the owner is told, commands are refused
    kEmpty,    // the TCU stops until the car is used
};
inline constexpr std::array kBatteryLimitsMv{12000, 11800, 11600};
inline constexpr int kMinBatteryMv = kBatteryLimitsMv[1];

// The voltage rises by itself once a load is gone: each level is only left 0.3 V above its limit.
// A voltage that cannot be read counts as low, or keeps a worse level.
Battery battery_level(std::optional<int> battery_mv, Battery previous);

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
