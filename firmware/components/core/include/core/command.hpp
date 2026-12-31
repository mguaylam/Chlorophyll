#pragma once

#include "core/time.hpp"

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

namespace chlorophyll {

// Everything the outside world may ask. There is no raw CAN action, on purpose.
enum class Action : std::uint8_t { kClimateOn, kClimateOff, kChargeStart, kRefresh, kConfigure };

std::string_view to_string(Action action);

// A message of the `cmd` topic, see docs/mqtt.md.
struct Command {
    Action action;
    WallTime expires_at;
    std::optional<WallTime> not_before = {};
    std::string id = {};  // copied into the results, may be empty

    bool operator==(const Command&) const = default;
};

// Why a command was not carried out: `reason` of the `result` topic.
enum class Reason : std::uint8_t {
    kBadMessage,
    kUnsupportedVersion,
    kUnknownAction,
    kClockNotSet,
    kBatteryLow,
    kCarOn,
    kTooFarAhead,
    kTooManyCommands,
    kQueueFull,
    kStorageFailed,
    kInterrupted,   // the TCU restarted while it was running
    kNoAnswer,      // the car did not wake up
    kCarAsleep,     // the car went to sleep before the end
    kNotConfirmed,  // sent, but the car never showed the change
};

std::string_view to_string(Reason reason);

struct Refusal {
    Reason reason;
    std::string id = {};
};

inline constexpr std::size_t kMaxCommandSize = 512;
inline constexpr std::size_t kMaxIdSize = 64;

std::expected<Command, Refusal> parse_command(std::string_view json);

}  // namespace chlorophyll
