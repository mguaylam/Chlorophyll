#pragma once

#include "core/time.hpp"

#include <optional>

namespace chlorophyll {

enum class Link { kNone, kCellular, kWifi };

// Chooses what carries MQTT: cellular first, a known Wi-Fi network when cellular does not work.
class LinkSelector {
public:
    explicit LinkSelector(Uptime now) : cellular_changed_(now), last_steady_(now) {}

    // `up` means that the broker can be reached that way, not only that the radio is connected.
    Link poll(Uptime now, bool cellular_up, bool wifi_up);

    // Turn the Wi-Fi radio on: cellular has not worked for a while.
    bool wifi_wanted() const { return wifi_wanted_; }

private:
    Uptime cellular_changed_;
    Uptime last_steady_;
    bool cellular_up_ = false;
    bool wifi_wanted_ = false;
    Link link_ = Link::kNone;
};

}  // namespace chlorophyll
