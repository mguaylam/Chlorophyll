#include "core/wake.hpp"

#include <algorithm>

namespace chlorophyll {
namespace {

// The bus is busy although the car is off: sleep without this pin, and try it again soon.
constexpr std::chrono::seconds kBusBusy = 5min;
constexpr std::chrono::seconds kShortNap = 1s;

}  // namespace

WakeUp plan_wake_up(const SleepPlan& plan, const WakePins& pins, std::uint32_t before, std::uint32_t high) {
    WakeUp wake_up{(pins.car | pins.can | (plan.bell_on ? pins.bell : 0)) & high, plan.duration};
    if ((pins.can & high) != pins.can) wake_up.after = std::min(plan.duration.value_or(kBusBusy), kBusBusy);
    // Switched on since the decision, and left out above: look again at once.
    if (pins.car & before & ~high) wake_up.after = kShortNap;
    return wake_up;
}

}  // namespace chlorophyll
