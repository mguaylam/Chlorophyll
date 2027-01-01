#pragma once

#include "core/time.hpp"

#include <optional>

namespace chlorophyll {

enum class Link { kNone, kCellular, kWifi };

// Chooses what carries MQTT: cellular first, a known Wi-Fi network when cellular does not work.
class LinkSelector {
public:
    explicit LinkSelector(Uptime now) : cellular_changed_(now), last_steady_(now) {}

    // `up`: an address was received from that network. broker_answers: through the link chosen last.
    Link poll(Uptime now, bool cellular_up, bool wifi_up, bool broker_answers);

    // Turn the Wi-Fi radio on: cellular has not worked for a while.
    bool wifi_wanted() const { return wifi_wanted_; }

private:
    Uptime cellular_changed_;
    Uptime last_steady_;
    Uptime last_answer_{};
    Uptime distrusted_until_{};  // cellular, which has an address but does not lead to the broker
    bool cellular_up_ = false;
    bool wifi_wanted_ = false;
    Link link_ = Link::kNone;
};

}  // namespace chlorophyll
