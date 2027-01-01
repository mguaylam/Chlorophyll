#include "core/messages.hpp"

#include "command_json.hpp"

#include <utility>

namespace chlorophyll {
namespace {

constexpr int kVersion = 1;

std::string_view to_string(Status status) {
    switch (status) {
        case Status::kReceived: return "received";
        case Status::kSent: return "sent";
        case Status::kConfirmed: return "confirmed";
        case Status::kFailed: return "failed";
        case Status::kExpired: return "expired";
        case Status::kRejected: return "rejected";
    }
    std::unreachable();
}

// Builds {"v": 1, ...} from what `fill` adds.
std::string message(auto fill) {
    JsonDocument json;
    json["v"] = kVersion;
    fill(json);
    std::string text;
    serializeJson(json, text);
    return text;
}

// A number with one decimal: 12.6 rather than 12.600000381.
SerializedValue<std::string> tenths(int value) {
    return serialized(std::to_string(value / 10) + '.' + std::to_string(value % 10));
}

}  // namespace

std::string result_message(std::string_view id, Status status, std::optional<Reason> reason,
                           std::optional<WallTime> at) {
    return message([&](JsonDocument& json) {
        if (!id.empty()) json["id"] = id;
        json["status"] = to_string(status);
        if (reason) json["reason"] = to_string(*reason);
        if (at) json["at"] = format_time(*at);
    });
}

std::string state_message(const CarState& state, std::optional<int> battery_mv, WallTime at) {
    return message([&](JsonDocument& json) {
        json["at"] = format_time(at);
        if (state.soc_permille) json["soc"] = tenths(*state.soc_permille);
        if (state.gids) json["gids"] = *state.gids;
        if (state.soh_percent) json["soh"] = *state.soh_percent;
        if (state.plugged) json["plugged"] = *state.plugged;
        if (state.charging) json["charging"] = *state.charging;
        if (state.climate) json["climate"] = *state.climate;
        if (battery_mv) json["battery_12v"] = tenths((*battery_mv + 50) / 100);
    });
}

std::string battery_message(int battery_mv, WallTime at) {
    return message([&](JsonDocument& json) {
        json["at"] = format_time(at);
        json["battery_12v"] = tenths((battery_mv + 50) / 100);
    });
}

std::string alert_message(Alert alert, std::optional<int> battery_mv, std::optional<WallTime> at) {
    return message([&](JsonDocument& json) {
        json["type"] = alert == Alert::kBatteryEmpty ? "battery_12v_empty" : "battery_12v_low";
        if (at) json["at"] = format_time(*at);
        if (battery_mv) json["battery_12v"] = tenths((*battery_mv + 50) / 100);
    });
}

std::string online_message() {
    return message([](JsonDocument& json) { json["status"] = "online"; });
}

std::string sleeping_message(std::optional<WallTime> next_check_in) {
    return message([&](JsonDocument& json) {
        json["status"] = "sleeping";
        if (next_check_in) json["next_check_in"] = format_time(*next_check_in);
    });
}

std::string lost_message() {
    return message([](JsonDocument& json) { json["status"] = "lost"; });
}

}  // namespace chlorophyll
