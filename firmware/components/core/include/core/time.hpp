#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>

namespace chlorophyll {

using namespace std::chrono_literals;

using WallTime = std::chrono::sys_seconds;    // UTC, known only once the network gave it
using Uptime = std::chrono::milliseconds;     // since start, never goes back

// "2026-12-29T19:30:00Z". Also takes fractions of a second and an offset such as "+00:00",
// which Home Assistant templates write.
std::optional<WallTime> parse_time(std::string_view text);

std::string format_time(WallTime time);

}  // namespace chlorophyll
