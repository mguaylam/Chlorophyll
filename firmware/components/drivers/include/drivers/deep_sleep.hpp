#pragma once

#include "core/parking.hpp"
#include "core/time.hpp"

#include <optional>

namespace chlorophyll::deep_sleep {

bool rung();  // a message from the modem ended the last deep sleep

// UTC, kept during deep sleep. Empty until the network gave it, after the 12 V was disconnected.
std::optional<WallTime> clock();

// Everything else must be stopped before. The next start goes through app_main() again.
[[noreturn]] void enter(const SleepPlan& plan);

}  // namespace chlorophyll::deep_sleep
