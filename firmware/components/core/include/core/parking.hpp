#pragma once

#include "core/time.hpp"

#include <optional>

namespace chlorophyll {

// What the TCU knows when it is about to go to deep sleep. Life of a parked TCU: docs/cellular-wake.md.
struct Parked {
    WallTime now;
    WallTime since;                             // when the car was last used
    std::optional<int> battery_mv;              // 12 V battery; unreadable counts as low
    bool doorbell_ready;                        // modem connected to the broker and subscribed
    bool bell_allowed;                          // it has not rung too often
    bool was_saving;                            // choice of the previous sleep
    std::optional<WallTime> planned_command{};  // next one in the queue
};

// The TCU is up this long before a planned command: time to connect, and drift of the clock.
inline constexpr std::chrono::seconds kEarly = 1min;

struct SleepPlan {
    bool saving;        // to spare the 12 V battery
    bool modem_on;      // connected to the broker while the ESP32 sleeps
    bool bell_on;       // a message wakes the ESP32; otherwise it waits for the next check-in
    WallTime check_in;  // when the TCU wakes up by itself, published in `link`

    bool operator==(const SleepPlan&) const = default;
};

SleepPlan plan_sleep(const Parked& parked);

}  // namespace chlorophyll
