#pragma once

#include "core/time.hpp"

#include <optional>

namespace chlorophyll {

// Updates and configuration go over Wi-Fi only. The modem never carries them.

struct UpdateConditions {
    bool on_wifi;
    bool car_on;
    bool command_waiting;
    std::optional<int> battery_mv;
};

// Whether a firmware update may start now. The signature is checked by the ESP-IDF, not here.
bool may_update(const UpdateConditions& conditions);

// When the TCU can be configured. The board has no button, and nothing stays open without a reason: a radio
// that listens all the time would empty the 12 V battery of a parked car in days.
//  - not configured yet: at the first start, and each time the car is on;
//  - at the owner's request, with the `configure` command;
//  - car on, and no network for ten minutes: the settings may be wrong.
class ConfigurationWindow {
public:
    // first_start: the 12 V was just connected.
    explicit ConfigurationWindow(bool first_start) : first_start_(first_start) {}

    void request(Uptime now) { open_until_ = now + kOpen; }
    void poll(Uptime now, bool configured, bool ignition, bool connected);

    bool is_open(Uptime now) const { return now < open_until_; }

private:
    static constexpr Uptime kOpen = 10min;  // after the last reason
    static constexpr Uptime kNoNetwork = 10min;

    bool first_start_;
    Uptime open_until_{};
    Uptime network_expected_since_{};
};

}  // namespace chlorophyll
