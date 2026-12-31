#include "core/service.hpp"

namespace chlorophyll {
namespace {

constexpr int kUpdateBatteryMv = 12200;  // proposal: more than for a command

}  // namespace

bool may_update(const UpdateConditions& conditions) {
    return conditions.on_wifi && !conditions.car_on && !conditions.command_waiting &&
           conditions.battery_mv.value_or(0) >= kUpdateBatteryMv;
}

void ConfigurationWindow::poll(Uptime now, bool configured, bool ignition, bool connected) {
    if (connected || !ignition) network_expected_since_ = now;
    const bool lost = now - network_expected_since_ >= kNoNetwork;
    if (lost || (!configured && (ignition || first_start_))) request(now);
    first_start_ = false;
}

}  // namespace chlorophyll
