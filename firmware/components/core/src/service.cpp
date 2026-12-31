#include "core/service.hpp"

#include <algorithm>

namespace chlorophyll {
namespace {

constexpr int kUpdateBatteryMv = 12200;  // proposal: a little more than for a command
constexpr Uptime kGestureTime = 10s;
constexpr Uptime kBounce = 300ms;  // shorter than anyone can turn it off and on again

}  // namespace

bool may_update(const UpdateConditions& conditions) {
    return conditions.on_wifi && !conditions.car_on && !conditions.command_waiting &&
           conditions.battery_mv.value_or(0) >= kUpdateBatteryMv;
}

bool ConfigurationGesture::on_ignition(bool on, Uptime now) {
    const bool switched_on = on && !was_on_;
    was_on_ = on;
    if (!switched_on || (count_ > 0 && now - switched_on_.back() < kBounce)) return false;

    std::ranges::rotate(switched_on_, switched_on_.begin() + 1);
    switched_on_.back() = now;
    count_ = std::min(count_ + 1, kTimes);
    if (count_ < kTimes || now - switched_on_.front() > kGestureTime) return false;
    count_ = 0;
    return true;
}

}  // namespace chlorophyll
