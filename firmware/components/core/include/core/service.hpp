#pragma once

#include "core/time.hpp"

#include <array>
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

// The board has no button: switching the ignition on three times within 10 s opens the
// configuration access point.
class ConfigurationGesture {
public:
    // On a parked car, the first time is what wakes the TCU up: it counts too.
    explicit ConfigurationGesture(bool woken_by_ignition) : was_on_(!woken_by_ignition) {}

    // To be called with each reading of IGN. True once, at the third time.
    bool on_ignition(bool on, Uptime now);

private:
    static constexpr int kTimes = 3;

    std::array<Uptime, kTimes> switched_on_{};  // oldest first
    int count_ = 0;
    bool was_on_;
};

}  // namespace chlorophyll
