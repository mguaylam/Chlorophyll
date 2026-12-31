#include "core/command.hpp"

#include "command_json.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace chlorophyll {
namespace {

constexpr std::array kActions{Action::kClimateOn, Action::kClimateOff, Action::kChargeStart, Action::kRefresh,
                              Action::kConfigure};

std::optional<std::string_view> text(JsonVariantConst value) {
    if (!value.is<JsonString>()) return std::nullopt;
    const auto string = value.as<JsonString>();
    return std::string_view(string.c_str(), string.size());
}

std::optional<WallTime> time(JsonVariantConst value) {
    const auto string = text(value);
    return string ? parse_time(*string) : std::nullopt;
}

}  // namespace

std::string_view to_string(Action action) {
    switch (action) {
        case Action::kClimateOn: return "climate_on";
        case Action::kClimateOff: return "climate_off";
        case Action::kChargeStart: return "charge_start";
        case Action::kRefresh: return "refresh";
        case Action::kConfigure: return "configure";
    }
    std::unreachable();
}

std::string_view to_string(Reason reason) {
    switch (reason) {
        case Reason::kBadMessage: return "bad_message";
        case Reason::kUnsupportedVersion: return "unsupported_version";
        case Reason::kUnknownAction: return "unknown_action";
        case Reason::kClockNotSet: return "clock_not_set";
        case Reason::kBatteryLow: return "battery_12v_low";
        case Reason::kCarOn: return "car_on";
        case Reason::kTooFarAhead: return "too_far_ahead";
        case Reason::kTooManyCommands: return "too_many_commands";
        case Reason::kQueueFull: return "queue_full";
        case Reason::kStorageFailed: return "storage_failed";
        case Reason::kInterrupted: return "interrupted";
        case Reason::kNoAnswer: return "no_answer";
        case Reason::kCarAsleep: return "car_asleep";
        case Reason::kNotConfirmed: return "not_confirmed";
    }
    std::unreachable();
}

std::expected<Command, Refusal> command_from_json(JsonObjectConst json) {
    Refusal refusal{Reason::kBadMessage};
    if (const auto id = json["id"]; !id.isNull()) {
        const auto value = text(id);
        if (!value || value->size() > kMaxIdSize) return std::unexpected(refusal);
        refusal.id = *value;
    }
    const auto refuse = [&](Reason reason) {
        refusal.reason = reason;
        return std::unexpected(refusal);
    };

    if (const auto version = json["v"]; !version.isNull() && !(version.is<int>() && version == 1)) {
        return refuse(Reason::kUnsupportedVersion);
    }

    const auto name = text(json["action"]);
    if (!name) return refuse(Reason::kBadMessage);
    const auto* action = std::ranges::find(kActions, *name, [](Action a) { return to_string(a); });
    if (action == kActions.end()) return refuse(Reason::kUnknownAction);

    const auto expires_at = time(json["expires_at"]);
    if (!expires_at) return refuse(Reason::kBadMessage);

    std::optional<WallTime> not_before;
    if (const auto value = json["not_before"]; !value.isNull()) {
        not_before = time(value);
        if (!not_before || *not_before >= *expires_at) return refuse(Reason::kBadMessage);
    }
    return Command{*action, *expires_at, not_before, std::move(refusal.id)};
}

void command_to_json(const Command& command, JsonObject json) {
    json["action"] = to_string(command.action);
    json["expires_at"] = format_time(command.expires_at);
    if (command.not_before) json["not_before"] = format_time(*command.not_before);
    if (!command.id.empty()) json["id"] = command.id;
}

std::expected<Command, Refusal> parse_command(std::string_view json) {
    JsonDocument document;
    if (json.size() > kMaxCommandSize || deserializeJson(document, json) || !document.is<JsonObjectConst>()) {
        return std::unexpected(Refusal{Reason::kBadMessage});
    }
    return command_from_json(document.as<JsonObjectConst>());
}

}  // namespace chlorophyll
