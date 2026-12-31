#include "core/rules.hpp"

#include <algorithm>
#include <utility>

namespace chlorophyll {

Battery battery_level(std::optional<int> battery_mv, Battery previous) {
    if (!battery_mv) return std::max(previous, Battery::kLow);
    constexpr int kHysteresisMv = 300;
    int level = 0;
    for (const int limit : kBatteryLimitsMv) {
        const bool already = std::to_underlying(previous) > level;
        if (*battery_mv >= limit + (already ? kHysteresisMv : 0)) break;
        ++level;
    }
    return static_cast<Battery>(level);
}

bool RateLimiter::try_take(WallTime now) {
    if (now < last_refill_) last_refill_ = now;  // the clock was corrected backwards
    const auto refills = (now - last_refill_) / kRefill;
    if (refills >= kBurst - available_) {
        available_ = kBurst;
        last_refill_ = now;
    } else {
        available_ += static_cast<int>(refills);
        last_refill_ += refills * kRefill;
    }
    if (available_ == 0) return false;
    --available_;
    return true;
}

Verdict judge(const Command& command, const Conditions& conditions, RateLimiter& limiter) {
    const auto refuse = [](Reason reason) { return Verdict{Ruling::kRefused, reason}; };

    if (!conditions.now) return refuse(Reason::kClockNotSet);
    if (*conditions.now >= command.expires_at) return {Ruling::kExpired};
    if (command.expires_at > *conditions.now + kHorizon) return refuse(Reason::kTooFarAhead);
    if (conditions.battery.value_or(Battery::kEmpty) >= Battery::kVeryLow) return refuse(Reason::kBatteryLow);
    // Nobody published what these requests do while driving.
    const bool harmless = command.action == Action::kRefresh || command.action == Action::kConfigure;
    if (conditions.car_on && !harmless) return refuse(Reason::kCarOn);
    if (!limiter.try_take(*conditions.now)) return refuse(Reason::kTooManyCommands);
    return {Ruling::kRun};
}

}  // namespace chlorophyll
