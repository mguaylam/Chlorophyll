#pragma once

#include "core/time.hpp"

#include <optional>

namespace chlorophyll {

// What the TCU knows when it is about to go to deep sleep. Durations only: it also has to sleep when it
// does not know the time. Life of a parked TCU: docs/cellular-wake.md.
struct Parked {
    std::optional<int> battery_mv;       // 12 V battery; unreadable counts as low
    bool doorbell_ready = false;         // modem connected to the broker and subscribed
    bool bell_allowed = true;            // it has not rung too often
    bool was_saving = false;             // choice of the previous sleep
    std::chrono::seconds unused_for{};   // since the car was last used
    std::optional<std::chrono::seconds> planned_in{};  // next command of the queue
    int sleeps_without_time = 0;         // in a row, before this one: no network was found
};

// The TCU is up this long before a planned command: time to connect, and drift of the clock.
inline constexpr std::chrono::seconds kEarly = 1min;

struct SleepPlan {
    bool saving;    // to spare the 12 V battery
    bool modem_on;  // connected to the broker while the ESP32 sleeps
    bool bell_on;   // a message wakes the ESP32; otherwise it waits for the next check-in
    std::chrono::seconds duration;  // until the TCU wakes up by itself

    bool operator==(const SleepPlan&) const = default;
};

SleepPlan plan_sleep(const Parked& parked);

}  // namespace chlorophyll
