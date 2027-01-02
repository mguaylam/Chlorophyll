#pragma once

#include "core/command.hpp"
#include "core/leaf.hpp"

#include <optional>
#include <string>

namespace chlorophyll {

// Messages the TCU publishes. Topics, fields and examples: docs/mqtt.md.

enum class Status { kReceived, kSent, kConfirmed, kFailed, kExpired, kRejected };

// `at` is left out if the clock is not set.
std::string result_message(std::string_view id, Status status, std::optional<Reason> reason,
                           std::optional<WallTime> at);

// `at` is when the values were read from the car. Unknown values are left out.
std::string state_message(const CarState& state, std::optional<int> battery_mv, WallTime at);

// The 12 V battery at rest.
std::string battery_message(int battery_mv, WallTime at);

enum class Alert : std::uint8_t {
    kBatteryLow,
    kBatteryEmpty,  // last message: the TCU stops until the car is used
};

// What the factory TCU told the owner about the charge.
enum class Notice : std::uint8_t { kChargeFinished, kNotPluggedIn };

std::string notice_message(Notice notice, bool quick, std::optional<int> soc_permille, std::optional<WallTime> at);

std::string alert_message(Alert alert, std::optional<int> battery_mv, std::optional<WallTime> at);

std::string online_message();
std::string sleeping_message(std::optional<WallTime> next_check_in);  // empty: none planned, or no time
std::string lost_message();  // last will: published by the broker

}  // namespace chlorophyll
