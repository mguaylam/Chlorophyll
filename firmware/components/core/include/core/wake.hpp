#pragma once

#include "core/parking.hpp"

#include <cstdint>
#include <optional>

namespace chlorophyll {

// Pins that can end deep sleep when they go low, as masks of GPIO numbers.
struct WakePins {
    std::uint32_t car;   // ACC and IGN
    std::uint32_t can;   // traffic on the bus
    std::uint32_t bell;  // from the modem
};

struct WakeUp {
    std::uint32_t pins;
    std::optional<std::chrono::seconds> after;  // empty: no timer

    bool operator==(const WakeUp&) const = default;
};

// `before`: pins that were high when the sleep was decided. `high`: pins that are high now. A pin that is
// already low would end the sleep at once: it is left out.
WakeUp plan_wake_up(const SleepPlan& plan, const WakePins& pins, std::uint32_t before, std::uint32_t high);

// An input is only believed once it has been the same for a while: contacts bounce.
class Steady {
public:
    explicit Steady(bool value) : value_(value), seen_(value) {}

    bool poll(Uptime now, bool input) {
        if (input != seen_) {
            seen_ = input;
            since_ = now;
        }
        if (now - since_ >= kDelay) value_ = seen_;
        return value_;
    }

    bool changing() const { return seen_ != value_; }

private:
    static constexpr Uptime kDelay = 50ms;

    bool value_;
    bool seen_;
    Uptime since_{};
};

}  // namespace chlorophyll
