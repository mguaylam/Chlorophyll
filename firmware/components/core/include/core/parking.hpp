#pragma once

#include "core/rules.hpp"
#include "core/time.hpp"

#include <optional>

namespace chlorophyll {

// What the TCU knows when it is about to go to deep sleep. Durations only: it also has to sleep when it
// does not know the time. Life of a parked TCU: docs/cellular-wake.md.
struct Parked {
    Battery battery = Battery::kGood;
    bool alert_waiting = false;          // the broker does not have the last alert yet: worth another try
    bool doorbell_ready = false;         // modem connected to the broker and subscribed
    bool bell_allowed = true;            // it has not rung too often
    std::chrono::seconds unused_for{};   // since the car was last used
    std::optional<std::chrono::seconds> planned_in{};  // next command of the queue
    int sleeps_without_time = 0;         // in a row, before this one: no network was found
};

// The TCU is up this long before a planned command: time to connect, and drift of the clock.
inline constexpr std::chrono::seconds kEarly = 1min;

struct SleepPlan {
    bool modem_on;  // connected to the broker while the ESP32 sleeps
    bool bell_on;   // a message wakes the ESP32; otherwise it waits for the next check-in
    std::optional<std::chrono::seconds> duration;  // until the TCU wakes up by itself; empty: never, only the car wakes it

    bool operator==(const SleepPlan&) const = default;
};

SleepPlan plan_sleep(const Parked& parked);

// A firmware that crashes again and again would empty the 12 V battery: rest between the tries.
std::optional<SleepPlan> rest_after_crashes(int crashes_in_a_row);

}  // namespace chlorophyll
