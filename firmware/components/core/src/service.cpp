#include "core/service.hpp"

namespace chlorophyll {
namespace {

constexpr int kUpdateBatteryMv = 12200;  // proposal: more than for a command
constexpr Uptime kTrial = 30s;           // for an early crash to show

}  // namespace

std::string_view update_refusal(const UpdateConditions& conditions) {
    if (conditions.car_on) return "car_on";
    if (conditions.command_waiting) return "command_waiting";
    if (conditions.battery_mv.value_or(0) < kUpdateBatteryMv) return "battery_12v_low";
    return "";
}

Trial judge_new_firmware(Uptime now, bool reached, bool configuration_open) {
    if (reached && now >= kTrial) return Trial::kKeep;
    return reached || configuration_open ? Trial::kWait : Trial::kGoBack;
}

void ConfigurationWindow::poll(Uptime now, bool configured, bool ignition, bool connected) {
    if (connected || !ignition) network_expected_since_ = now;
    const bool lost = now - network_expected_since_ >= kNoNetwork;
    if (lost || (!configured && (ignition || first_start_))) request(now);
    first_start_ = false;
}

}  // namespace chlorophyll
