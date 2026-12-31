#include "core/rules.hpp"

namespace chlorophyll {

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
    if (conditions.battery_mv.value_or(0) < kMinBatteryMv) return refuse(Reason::kBatteryLow);
    // Nobody published what these requests do while driving. Reading the battery stays allowed.
    if (conditions.car_on && command.action != Action::kRefresh) return refuse(Reason::kCarOn);
    if (!limiter.try_take(*conditions.now)) return refuse(Reason::kTooManyCommands);
    return {Ruling::kRun};
}

}  // namespace chlorophyll
